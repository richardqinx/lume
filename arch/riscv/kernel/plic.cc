/*
 * Lume Kernel
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Richard Qin
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */
// Multi-CPU RISC-V PLIC driver implementing Lume's irq_controller interface.

#include <arch/plic.h>

#include <arch/trap.h>
#include <ktl/array.h>
#include <lib/hwreg/bitfields.h>
#include <lib/hwreg/mmio.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/irq.h>
#include <lume/irq_controller.h>
#include <lume/spin_lock.h>
#include <lume/thread_annotations.h>

namespace
{

constexpr uint32_t PLIC_CONTEXT_INVALID = UINT32_MAX;
constexpr uint32_t PLIC_MAX_SOURCES = 1024;
constexpr uint32_t PLIC_DEFAULT_PRIORITY = 1;
constexpr uint32_t PLIC_THRESHOLD_ALLOW_ALL = 0;
constexpr uint32_t PLIC_THRESHOLD_MASK_ALL = 0xffffffffu;

class plic_priority_reg
    : public hwreg::register_base<plic_priority_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, priority);

  static hwreg::register_addr<plic_priority_reg>
  get (uint32_t source) noexcept
  {
    return { 4u * source };
  }
};

class plic_enable_reg : public hwreg::register_base<plic_enable_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, bits);

  static hwreg::register_addr<plic_enable_reg>
  get (uint32_t context, uint32_t word) noexcept
  {
    return { 0x2000u + (0x80u * context) + (4u * word) };
  }
};

class plic_threshold_reg
    : public hwreg::register_base<plic_threshold_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, threshold);

  static hwreg::register_addr<plic_threshold_reg>
  get (uint32_t context) noexcept
  {
    return { 0x200000u + (0x1000u * context) };
  }
};

class plic_claim_complete_reg
    : public hwreg::register_base<plic_claim_complete_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, source_id);

  static hwreg::register_addr<plic_claim_complete_reg>
  get (uint32_t context) noexcept
  {
    return { 0x200004u + (0x1000u * context) };
  }
};

class plic_controller final : public irq_controller
{
public:
  constexpr plic_controller () noexcept = default;

  void
  register_cpu_context (cpu_id_t cpu_id, uint32_t s_context_id) noexcept
  {
    LX_ASSERT (cpu_id < MAX_CPUS);
    LX_ASSERT (s_context_id != PLIC_CONTEXT_INVALID);
    m_cpu_contexts[cpu_id] = s_context_id;
    m_cpu_context_valid[cpu_id] = true;
  }

  [[nodiscard]] lx_status_t
  init (uintptr_t mmio_vaddr, uint32_t num_irqs,
        uint32_t base_global_irq) noexcept
  {
    if (mmio_vaddr == 0 || num_irqs < 2 || num_irqs > PLIC_MAX_SOURCES)
      {
        return LX_ERR_INVALID_ARGS;
      }

    {
      irq_spin_lock_guard guard (&m_lock);
      m_mmio_base = mmio_vaddr;
      m_num_irqs = num_irqs;
      m_base_global_irq = base_global_irq;

      hwreg::register_mmio mmio = plic_mmio ();
      const cpu_set default_aff = cpu_set::single (0);
      for (uint32_t src = 1; src < num_irqs; ++src)
        {
          plic_priority_reg::get (src).from_value (0).write_to (&mmio);
          m_source_affinity[src] = default_aff;
          m_source_enabled[src] = false;
        }
    }

    set_domain ("riscv-plic", base_global_irq, num_irqs);
    return irq_register_controller (this);
  }

  void
  handle_irq () noexcept
  {
    LX_DEBUG_ASSERT (arch_irqs_disabled ());
    LX_DEBUG_ASSERT (in_hard_irq ());

    const cpu_id_t cid = cur_cpu ()->cpu_id;
    LX_ASSERT (cid < MAX_CPUS && m_cpu_context_valid[cid]);
    hwreg::register_mmio mmio = plic_mmio ();
    const auto claim_addr = plic_claim_complete_reg::get (m_cpu_contexts[cid]);

    while (true)
      {
        const uint32_t source = claim_addr.read_from (&mmio).source_id ();
        if (source == 0)
          {
            // Spurious or all pending external IRQs serviced.
            break;
          }
        if (source >= m_num_irqs) [[unlikely]]
          {
            irq_note_spurious (m_base_global_irq);
            claim_addr.from_value (0).set_source_id (source).write_to (&mmio);
            continue;
          }
        irq_dispatch_hwirq (this, source);
      }
  }

  lx_status_t
  mask (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq >= m_num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    apply_source_locked (hwirq, false);
    return LX_OK;
  }

  lx_status_t
  unmask (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq >= m_num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    apply_source_locked (hwirq, true);
    return LX_OK;
  }

  void
  eoi (uint32_t hwirq) noexcept override
  {
    LX_DEBUG_ASSERT (arch_irqs_disabled ());
    if (hwirq == 0 || hwirq >= m_num_irqs)
      {
        return;
      }
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    if (cid < MAX_CPUS && m_cpu_context_valid[cid])
      {
        hwreg::register_mmio mmio = plic_mmio ();
        plic_claim_complete_reg::get (m_cpu_contexts[cid])
            .from_value (0)
            .set_source_id (hwirq)
            .write_to (&mmio);
      }
  }

  lx_status_t
  disable_line (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq >= m_num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    apply_source_locked (hwirq, false);
    hwreg::register_mmio mmio = plic_mmio ();
    plic_priority_reg::get (hwirq).from_value (0).write_to (&mmio);
    return LX_OK;
  }

  lx_status_t
  enable_line (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq >= m_num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    hwreg::register_mmio mmio = plic_mmio ();
    plic_priority_reg::get (hwirq)
        .from_value (0)
        .set_priority (PLIC_DEFAULT_PRIORITY)
        .write_to (&mmio);
    apply_source_locked (hwirq, true);
    return LX_OK;
  }

  lx_status_t
  configure (uint32_t hwirq, irq_trigger_mode, irq_polarity) noexcept override
  {
    // Standard RISC-V PLIC does not expose programmable trigger/polarity
    // registers; source mode is fixed by platform wiring.
    if (hwirq == 0 || hwirq >= m_num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    return LX_OK;
  }

  lx_status_t
  set_affinity (uint32_t hwirq, const cpu_set &targets) noexcept override
  {
    if (hwirq == 0 || hwirq >= m_num_irqs || targets.empty ())
      {
        return LX_ERR_INVALID_ARGS;
      }

    irq_spin_lock_guard guard (&m_lock);
    m_source_affinity[hwirq] = targets;
    if (m_source_enabled[hwirq])
      {
        apply_source_locked (hwirq, true);
      }
    return LX_OK;
  }

  void
  init_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    LX_ASSERT (cid < MAX_CPUS && m_cpu_context_valid[cid]);
    const uint32_t ctx = m_cpu_contexts[cid];
    hwreg::register_mmio mmio = plic_mmio ();

    // Clear all enable bits on this context before opening threshold.
    const uint32_t words = (m_num_irqs + 31u) / 32u;
    for (uint32_t w = 0; w < words; ++w)
      {
        plic_enable_reg::get (ctx, w).from_value (0).write_to (&mmio);
      }
    plic_threshold_reg::get (ctx)
        .from_value (0)
        .set_threshold (PLIC_THRESHOLD_ALLOW_ALL)
        .write_to (&mmio);
  }

  void
  shutdown_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    if (cid < MAX_CPUS && m_cpu_context_valid[cid])
      {
        hwreg::register_mmio mmio = plic_mmio ();
        plic_threshold_reg::get (m_cpu_contexts[cid])
            .from_value (0)
            .set_threshold (PLIC_THRESHOLD_MASK_ALL)
            .write_to (&mmio);
      }
  }

  lx_status_t
  suspend_cpu () noexcept override
  {
    shutdown_cpu ();
    return LX_OK;
  }

  lx_status_t
  resume_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    LX_ASSERT (cid < MAX_CPUS && m_cpu_context_valid[cid]);
    const uint32_t ctx = m_cpu_contexts[cid];

    irq_spin_lock_guard guard (&m_lock);
    hwreg::register_mmio mmio = plic_mmio ();
    const uint32_t words = (m_num_irqs + 31u) / 32u;
    for (uint32_t w = 0; w < words; ++w)
      {
        plic_enable_reg::get (ctx, w).from_value (0).write_to (&mmio);
      }
    for (uint32_t src = 1; src < m_num_irqs; ++src)
      {
        if (m_source_enabled[src] && m_source_affinity[src].test (cid))
          {
            plic_priority_reg::get (src)
                .from_value (0)
                .set_priority (PLIC_DEFAULT_PRIORITY)
                .write_to (&mmio);
            update_context_bit_locked (ctx, src, true);
          }
      }
    plic_threshold_reg::get (ctx)
        .from_value (0)
        .set_threshold (PLIC_THRESHOLD_ALLOW_ALL)
        .write_to (&mmio);
    return LX_OK;
  }

private:
  [[nodiscard]] hwreg::register_mmio
  plic_mmio () const noexcept
  {
    return hwreg::register_mmio (m_mmio_base);
  }

  void
  update_context_bit_locked (uint32_t context, uint32_t source,
                             bool enable) noexcept TA_REQ (m_lock)
  {
    hwreg::register_mmio mmio = plic_mmio ();
    auto reg = plic_enable_reg::get (context, source / 32u).read_from (&mmio);
    uint32_t val = reg.bits ();
    const uint32_t bit = uint32_t{ 1 } << (source % 32u);
    if (enable)
      {
        val |= bit;
      }
    else
      {
        val &= ~bit;
      }
    reg.set_bits (val).write_to (&mmio);
  }

  void
  apply_source_locked (uint32_t source, bool enabled) noexcept TA_REQ (m_lock)
  {
    m_source_enabled[source] = enabled;

    for (cpu_id_t cid = 0; cid < MAX_CPUS; ++cid)
      {
        if (!m_cpu_context_valid[cid])
          {
            continue;
          }
        const bool target_on = enabled && m_source_affinity[source].test (cid);
        update_context_bit_locked (m_cpu_contexts[cid], source, target_on);
      }
  }

  irq_spin_lock m_lock;
  uintptr_t m_mmio_base = 0;
  uint32_t m_num_irqs = 0;
  uint32_t m_base_global_irq = 0;

  // Per-CPU S-mode context ID discovered from FDT interrupts-extended.
  ktl::array<uint32_t, MAX_CPUS> m_cpu_contexts{};
  ktl::array<bool, MAX_CPUS> m_cpu_context_valid{};

  // Per-source routing affinity and enabled state.
  ktl::array<cpu_set, PLIC_MAX_SOURCES>
      m_source_affinity TA_GUARDED (m_lock){};
  ktl::array<bool, PLIC_MAX_SOURCES> m_source_enabled TA_GUARDED (m_lock){};
};

constinit plic_controller g_plic{};

} // namespace

void
plic_register_cpu_context (cpu_id_t cpu_id, uint32_t s_context_id) noexcept
{
  g_plic.register_cpu_context (cpu_id, s_context_id);
}

lx_status_t
plic_init (uintptr_t mmio_vaddr, uint32_t num_irqs,
           uint32_t base_global_irq) noexcept
{
  const lx_status_t st = g_plic.init (mmio_vaddr, num_irqs, base_global_irq);
  if (st != LX_OK)
    {
      return st;
    }

  riscv_register_external_irq_handler (&plic_handle_irq);
  return LX_OK;
}

void
plic_handle_irq () noexcept
{
  g_plic.handle_irq ();
}
