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
// x86-64 Local APIC (xAPIC MMIO + x2APIC MSR) driver, IPI delivery, and
// LAPIC TSC-Deadline / One-Shot hardware timer backend built on lib/hwreg.

#include <arch/apic.h>

#include <arch/trap.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lib/affine/ratio.h>
#include <lib/hwreg/bitfields.h>
#include <lib/hwreg/mmio.h>
#include <lib/hwreg/x86msr.h>
#include <lume/arch_cpu.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/irq_controller.h>
#include <lume/spin_lock.h>
#include <lume/thread_annotations.h>
#include <lume/time.h>

namespace
{

// xAPIC MMIO register offsets (x2APIC MSR = 0x800 + (offset >> 4)).
constexpr uint32_t LAPIC_REG_TPR = 0x080;
constexpr uint32_t LAPIC_REG_EOI = 0x0b0;
constexpr uint32_t LAPIC_REG_SVR = 0x0f0;
constexpr uint32_t LAPIC_REG_ESR = 0x280;
constexpr uint32_t LAPIC_REG_ICR_LO = 0x300;
constexpr uint32_t LAPIC_REG_ICR_HI = 0x310;
constexpr uint32_t LAPIC_REG_LVT_TIMER = 0x320;
constexpr uint32_t LAPIC_REG_LVT_ERROR = 0x370;
constexpr uint32_t LAPIC_REG_TIMER_INIT = 0x380;
constexpr uint32_t LAPIC_REG_TIMER_DIV = 0x3e0;

constexpr uint32_t MSR_IA32_APIC_BASE = 0x1bu;
constexpr uint32_t MSR_IA32_TSC_DEADLINE = 0x6e0u;
constexpr uint32_t MSR_X2APIC_BASE = 0x800u;
constexpr uint32_t MSR_X2APIC_ICR = 0x830u;

constexpr uint32_t LVT_TIMER_MODE_ONESHOT = 0u;
constexpr uint32_t LVT_TIMER_MODE_TSC_DEADLINE = 2u;
constexpr uint32_t TIMER_DIV_BY_1 = 0x0bu;

class ia32_apic_base_msr
    : public hwreg::register_base<ia32_apic_base_msr, uint64_t>
{
public:
  DEF_BIT (11, apic_global_enable);
  DEF_BIT (10, x2apic_enable);

  static hwreg::register_addr<ia32_apic_base_msr>
  get () noexcept
  {
    return { MSR_IA32_APIC_BASE };
  }
};

class ia32_tsc_deadline_msr
    : public hwreg::register_base<ia32_tsc_deadline_msr, uint64_t>
{
public:
  DEF_FIELD (63, 0, deadline);

  static hwreg::register_addr<ia32_tsc_deadline_msr>
  get () noexcept
  {
    return { MSR_IA32_TSC_DEADLINE };
  }
};

class lapic_svr_reg : public hwreg::register_base<lapic_svr_reg, uint32_t>
{
public:
  DEF_BIT (8, apic_enable);
  DEF_FIELD (7, 0, spurious_vector);

  static hwreg::register_addr<lapic_svr_reg>
  get () noexcept
  {
    return { LAPIC_REG_SVR };
  }
};

class lapic_lvt_timer_reg
    : public hwreg::register_base<lapic_lvt_timer_reg, uint32_t>
{
public:
  DEF_FIELD (18, 17, timer_mode);
  DEF_BIT (16, masked);
  DEF_FIELD (7, 0, vector);

  static hwreg::register_addr<lapic_lvt_timer_reg>
  get () noexcept
  {
    return { LAPIC_REG_LVT_TIMER };
  }
};

class lapic_lvt_error_reg
    : public hwreg::register_base<lapic_lvt_error_reg, uint32_t>
{
public:
  DEF_BIT (16, masked);
  DEF_FIELD (7, 0, vector);

  static hwreg::register_addr<lapic_lvt_error_reg>
  get () noexcept
  {
    return { LAPIC_REG_LVT_ERROR };
  }
};

class lapic_icr_lo_reg
    : public hwreg::register_base<lapic_icr_lo_reg, uint32_t>
{
public:
  DEF_BIT (14, level_assert);
  DEF_BIT (12, delivery_pending);
  DEF_FIELD (7, 0, vector);

  static hwreg::register_addr<lapic_icr_lo_reg>
  get () noexcept
  {
    return { LAPIC_REG_ICR_LO };
  }
};

class lapic_icr_hi_reg
    : public hwreg::register_base<lapic_icr_hi_reg, uint32_t>
{
public:
  DEF_FIELD (31, 24, destination);

  static hwreg::register_addr<lapic_icr_hi_reg>
  get () noexcept
  {
    return { LAPIC_REG_ICR_HI };
  }
};

class lapic_x2apic_icr_msr
    : public hwreg::register_base<lapic_x2apic_icr_msr, uint64_t>
{
public:
  DEF_FIELD (63, 32, destination);
  DEF_FIELD (7, 0, vector);

  static hwreg::register_addr<lapic_x2apic_icr_msr>
  get () noexcept
  {
    return { MSR_X2APIC_ICR };
  }
};

constinit uintptr_t g_lapic_mmio = 0;
constinit bool g_use_x2apic = false;
constinit bool g_has_tsc_deadline = false;
constinit affine::ratio g_tsc_to_apic_bus{};
constinit ktl::array<uint32_t, MAX_CPUS> g_cpu_apic_ids{};

// Unified hwreg I/O adapter dispatching a LAPIC register offset to either
// x2APIC MSRs (0x800 + (off >> 4)) or xAPIC MMIO (hwreg::register_mmio).
class lapic_io
{
public:
  template <typename IntType>
  [[nodiscard]] IntType
  read (uint32_t offset) const noexcept
  {
    if (g_use_x2apic)
      {
        const hwreg::x86_msr_io msr{};
        return static_cast<IntType> (
            msr.read<uint64_t> (MSR_X2APIC_BASE + (offset >> 4)));
      }
    const hwreg::register_mmio mmio (g_lapic_mmio);
    return mmio.read<IntType> (offset);
  }

  template <typename IntType>
  void
  write (IntType val, uint32_t offset) const noexcept
  {
    if (g_use_x2apic)
      {
        const hwreg::x86_msr_io msr{};
        msr.write<uint64_t> (val, MSR_X2APIC_BASE + (offset >> 4));
        return;
      }
    const hwreg::register_mmio mmio (g_lapic_mmio);
    mmio.write<IntType> (val, offset);
  }
};

void
lapic_send_ipi_vector (uint32_t dest_apic_id, uint8_t vector) noexcept
{
  if (g_use_x2apic)
    {
      hwreg::x86_msr_io msr{};
      lapic_x2apic_icr_msr::get ()
          .from_value (0)
          .set_destination (dest_apic_id)
          .set_vector (vector)
          .write_to (&msr);
      return;
    }

  lapic_io io{};
  while (lapic_icr_lo_reg::get ().read_from (&io).delivery_pending () != 0)
    {
      arch_pause ();
    }
  lapic_icr_hi_reg::get ()
      .from_value (0)
      .set_destination (dest_apic_id)
      .write_to (&io);
  lapic_icr_lo_reg::get ()
      .from_value (0)
      .set_level_assert (1)
      .set_vector (vector)
      .write_to (&io);
}

uint8_t
vector_for_ipi_reason (ipi_reason reason) noexcept
{
  switch (reason)
    {
    case ipi_reason::RESCHEDULE:
      return X86_VEC_IPI_RESCHED;
    case ipi_reason::TLB_SHOOTDOWN:
      return X86_VEC_IPI_TLB;
    case ipi_reason::SYNC_ICACHE:
      return X86_VEC_IPI_SYNC_ICACHE;
    case ipi_reason::HALT:
      return X86_VEC_IPI_HALT;
    }
  return X86_VEC_IPI_RESCHED;
}

// ---- x86_timer_hw_ops backend (plugs into arch/x86/kernel/timer.cc) ----

void
lapic_timer_set_oneshot (int64_t raw_deadline) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());

  if (g_has_tsc_deadline)
    {
      hwreg::x86_msr_io msr{};
      const uint64_t target
          = (raw_deadline > 0) ? static_cast<uint64_t> (raw_deadline) : 1;
      // Intel SDM requires mfence/lfence before WRMSR to IA32_TSC_DEADLINE
      // in xAPIC mode; issuing mfence keeps both modes strictly ordered.
      __asm__ __volatile__ ("mfence" ::: "memory");
      ia32_tsc_deadline_msr::get ()
          .from_value (0)
          .set_deadline (target)
          .write_to (&msr);
      return;
    }

  // Fallback LAPIC one-shot countdown mode: convert remaining TSC ticks to
  // APIC bus ticks (clamped to [1, UINT32_MAX]).
  const int64_t now = arch_raw_ticks ();
  const int64_t delta_tsc = (raw_deadline > now) ? (raw_deadline - now) : 0;
  int64_t bus_ticks = g_tsc_to_apic_bus.scale (delta_tsc);
  if (bus_ticks <= 0)
    {
      bus_ticks = 1;
    }
  else if (bus_ticks > static_cast<int64_t> (UINT32_MAX))
    {
      bus_ticks = static_cast<int64_t> (UINT32_MAX);
    }

  lapic_io io{};
  lapic_lvt_timer_reg::get ()
      .from_value (0)
      .set_timer_mode (LVT_TIMER_MODE_ONESHOT)
      .set_vector (X86_VEC_LAPIC_TIMER)
      .write_to (&io);
  io.write<uint32_t> (static_cast<uint32_t> (bus_ticks), LAPIC_REG_TIMER_INIT);
}

void
lapic_timer_stop () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  if (g_has_tsc_deadline)
    {
      hwreg::x86_msr_io msr{};
      ia32_tsc_deadline_msr::get ().from_value (0).write_to (&msr);
    }
  else
    {
      const lapic_io io{};
      io.write<uint32_t> (0, LAPIC_REG_TIMER_INIT);
    }
}

void
lapic_timer_shutdown () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  lapic_timer_stop ();
  lapic_io io{};
  lapic_lvt_timer_reg::get ()
      .from_value (0)
      .set_masked (1)
      .set_vector (X86_VEC_LAPIC_TIMER)
      .write_to (&io);
}

constinit const x86_timer_hw_ops LAPIC_TIMER_OPS{
  .set_oneshot = lapic_timer_set_oneshot,
  .stop = lapic_timer_stop,
  .shutdown = lapic_timer_shutdown,
};

// ---- Local APIC MSI / MSI-X irq_controller (Intel SDM Vol. 3A §10.11) ----

constexpr uint32_t MAX_LAPIC_MSI_IRQS = 192;
constexpr uint32_t X86_MSI_ADDR_BASE = 0xfee0u;

class x86_msi_addr_reg
    : public hwreg::register_base<x86_msi_addr_reg, uint32_t>
{
public:
  DEF_FIELD (31, 20, fee_prefix);
  DEF_FIELD (19, 12, dest_id);
  DEF_BIT (3, redirection_hint);
  DEF_BIT (2, dest_mode_logical);
};

class x86_msi_data_reg
    : public hwreg::register_base<x86_msi_data_reg, uint32_t>
{
public:
  DEF_BIT (15, trigger_level);
  DEF_BIT (14, level_assert);
  DEF_FIELD (10, 8, delivery_mode);
  DEF_FIELD (7, 0, vector);
};

class lapic_msi_controller final : public irq_controller
{
public:
  constexpr lapic_msi_controller () noexcept = default;

  [[nodiscard]] lx_status_t
  init (uint32_t base_global_irq, uint32_t max_irqs) noexcept
  {
    if (max_irqs == 0 || max_irqs > MAX_LAPIC_MSI_IRQS)
      {
        return LX_ERR_INVALID_ARGS;
      }

    {
      irq_spin_lock_guard guard (&m_lock);
      if (m_active)
        {
          return LX_ERR_ALREADY_EXISTS;
        }
      m_max_irqs = max_irqs;
      for (uint32_t i = 0; i < MAX_LAPIC_MSI_IRQS; ++i)
        {
          m_slot_used[i] = false;
          m_slot_vectors[i] = 0;
        }
      m_active = true;
    }

    set_domain ("x86-lapic-msi", base_global_irq, max_irqs);
    const lx_status_t st = irq_register_controller (this);
    if (st != LX_OK)
      {
        irq_spin_lock_guard guard (&m_lock);
        m_active = false;
      }
    return st;
  }

  lx_status_t
  mask (uint32_t hwirq) noexcept override
  {
    if (hwirq >= m_max_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    // Per-vector MSI/MSI-X masking lives in PCI capability / MSI-X table.
    return LX_ERR_NOT_SUPPORTED;
  }

  lx_status_t
  unmask (uint32_t hwirq) noexcept override
  {
    if (hwirq >= m_max_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    return LX_ERR_NOT_SUPPORTED;
  }

  void
  eoi (uint32_t) noexcept override
  {
    lapic_eoi ();
  }

  lx_status_t
  disable_line (uint32_t hwirq) noexcept override
  {
    if (hwirq >= m_max_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    return LX_OK;
  }

  lx_status_t
  enable_line (uint32_t hwirq) noexcept override
  {
    if (hwirq >= m_max_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    return m_slot_used[hwirq] ? LX_OK : LX_ERR_BAD_STATE;
  }

  lx_status_t
  configure (uint32_t hwirq, irq_trigger_mode mode,
             irq_polarity polarity) noexcept override
  {
    if (hwirq >= m_max_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    if (mode != irq_trigger_mode::EDGE || polarity != irq_polarity::HIGH)
      {
        return LX_ERR_NOT_SUPPORTED;
      }
    return LX_OK;
  }

  lx_status_t
  set_affinity (uint32_t hwirq, const cpu_set &targets) noexcept override
  {
    if (hwirq >= m_max_irqs || targets.empty ())
      {
        return LX_ERR_INVALID_ARGS;
      }
    // Re-targeting an active MSI vector requires reprogramming the PCI device's
    // Message Address register (handled by the PCIe MSI layer / IOMMU IRTE).
    return LX_ERR_NOT_SUPPORTED;
  }

  lx_status_t
  suspend_cpu () noexcept override
  {
    lapic_shutdown_cpu ();
    return LX_OK;
  }

  lx_status_t
  resume_cpu () noexcept override
  {
    lapic_init_cpu ();
    return LX_OK;
  }

  [[nodiscard]] bool
  msi_is_supported () const noexcept override
  {
    return true;
  }

  [[nodiscard]] lx::result<irq_msi_block>
  msi_alloc_block (uint32_t count, bool is_msix) noexcept override
  {
    if (count == 0 || count > 32 || (count & (count - 1u)) != 0)
      {
        return lx::error (LX_ERR_INVALID_ARGS);
      }

    uint32_t slot = m_max_irqs;
    {
      irq_spin_lock_guard guard (&m_lock);
      if (!m_active)
        {
          return lx::error (LX_ERR_BAD_STATE);
        }
      for (uint32_t i = 0; i + count <= m_max_irqs; ++i)
        {
          bool free_run = true;
          for (uint32_t j = 0; j < count; ++j)
            {
              if (m_slot_used[i + j])
                {
                  free_run = false;
                  break;
                }
            }
          if (free_run)
            {
              for (uint32_t j = 0; j < count; ++j)
                {
                  m_slot_used[i + j] = true;
                }
              slot = i;
              break;
            }
        }
    }

    if (slot == m_max_irqs)
      {
        return lx::error (LX_ERR_NO_RESOURCES);
      }

    const uint32_t base_global = base_irq () + slot;
    const auto vec_res = x86_alloc_external_vector_block (base_global, count);
    if (vec_res.is_error ())
      {
        irq_spin_lock_guard guard (&m_lock);
        for (uint32_t j = 0; j < count; ++j)
          {
            m_slot_used[slot + j] = false;
          }
        return lx::error (vec_res.error_value ());
      }

    const uint8_t base_vec = vec_res.value ();
    {
      irq_spin_lock_guard guard (&m_lock);
      for (uint32_t j = 0; j < count; ++j)
        {
          m_slot_vectors[slot + j] = static_cast<uint8_t> (base_vec + j);
        }
    }

    const uint32_t dest_apic = x86_cpu_to_apic_id (0);
    x86_msi_addr_reg addr{};
    addr.set_fee_prefix (X86_MSI_ADDR_BASE)
        .set_dest_id (dest_apic & 0xffu)
        .set_redirection_hint (0)
        .set_dest_mode_logical (0);

    x86_msi_data_reg data{};
    data.set_trigger_level (0)
        .set_level_assert (0)
        .set_delivery_mode (0)
        .set_vector (base_vec);

    irq_msi_block block{};
    block.target_addr = addr.reg_value ();
    block.target_data = data.reg_value ();
    block.base_irq = base_global;
    block.num_irqs = count;
    block.is_msix = is_msix;
    block.allocated = true;
    return lx::ok (block);
  }

  void
  msi_free_block (irq_msi_block *block) noexcept override
  {
    if (block == nullptr || !block->allocated || block->num_irqs == 0)
      {
        return;
      }
    if (block->base_irq < base_irq ())
      {
        return;
      }
    const uint32_t slot = block->base_irq - base_irq ();
    if (slot >= m_max_irqs || block->num_irqs > (m_max_irqs - slot))
      {
        return;
      }

    uint8_t base_vec = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      base_vec = m_slot_vectors[slot];
      for (uint32_t j = 0; j < block->num_irqs; ++j)
        {
          m_slot_used[slot + j] = false;
          m_slot_vectors[slot + j] = 0;
        }
    }

    if (base_vec != 0)
      {
        x86_free_external_vector_block (base_vec, block->num_irqs);
      }
    block->allocated = false;
  }

  lx_status_t
  msi_mask_unmask (const irq_msi_block *block, uint32_t msi_id,
                   bool) noexcept override
  {
    if (block == nullptr || !block->allocated || msi_id >= block->num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    // x86 LAPIC has no per-vector MSI mask register; PCIe MSI-X table handles
    // masking in the bus driver.
    return LX_ERR_NOT_SUPPORTED;
  }

private:
  irq_spin_lock m_lock;
  uint32_t m_max_irqs = 0;
  bool m_active TA_GUARDED (m_lock) = false;
  ktl::array<bool, MAX_LAPIC_MSI_IRQS> m_slot_used TA_GUARDED (m_lock){};
  ktl::array<uint8_t, MAX_LAPIC_MSI_IRQS> m_slot_vectors TA_GUARDED (m_lock){};
};

constinit lapic_msi_controller g_lapic_msi{};

} // namespace

void
x86_register_apic_id (cpu_id_t cpu_id, uint32_t apic_id) noexcept
{
  LX_ASSERT (cpu_id < MAX_CPUS);
  g_cpu_apic_ids[cpu_id] = apic_id;
}

uint32_t
x86_cpu_to_apic_id (cpu_id_t cpu_id) noexcept
{
  LX_DEBUG_ASSERT (cpu_id < MAX_CPUS);
  return g_cpu_apic_ids[cpu_id];
}

void
lapic_init_early (uintptr_t mmio_vaddr, bool use_x2apic, bool has_tsc_deadline,
                  uint64_t bus_freq_hz) noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (use_x2apic || mmio_vaddr != 0);

  g_lapic_mmio = mmio_vaddr;
  g_use_x2apic = use_x2apic;
  g_has_tsc_deadline = has_tsc_deadline;

  if (!has_tsc_deadline && bus_freq_hz > 0 && time_ticks_per_second () > 0)
    {
      uint64_t num = bus_freq_hz;
      uint64_t den = time_ticks_per_second ();
      affine::ratio::reduce (&num, &den);
      while (num > UINT32_MAX || den > UINT32_MAX)
        {
          num >>= 1;
          den >>= 1;
        }
      if (num > 0 && den > 0)
        {
          g_tsc_to_apic_bus = affine::ratio (static_cast<uint32_t> (num),
                                             static_cast<uint32_t> (den));
        }
    }

  x86_timer_register_hw_ops (&LAPIC_TIMER_OPS);
}

void
lapic_init_cpu () noexcept
{
  LX_ASSERT (arch_irqs_disabled ());

  hwreg::x86_msr_io msr{};
  auto apic_base = ia32_apic_base_msr::get ().read_from (&msr);
  apic_base.set_apic_global_enable (1);
  if (g_use_x2apic)
    {
      apic_base.set_x2apic_enable (1);
    }
  apic_base.write_to (&msr);

  // Accept all interrupt priorities and enable LAPIC with spurious vector.
  lapic_io io{};
  io.write<uint32_t> (0, LAPIC_REG_TPR);
  lapic_svr_reg::get ()
      .from_value (0)
      .set_apic_enable (1)
      .set_spurious_vector (X86_VEC_LAPIC_SPURIOUS)
      .write_to (&io);

  // Clear error status and arm LVT error vector.
  io.write<uint32_t> (0, LAPIC_REG_ESR);
  lapic_lvt_error_reg::get ()
      .from_value (0)
      .set_vector (X86_VEC_LAPIC_ERROR)
      .write_to (&io);

  // Configure LVT timer in TSC-Deadline or One-Shot mode (initially disarmed).
  io.write<uint32_t> (TIMER_DIV_BY_1, LAPIC_REG_TIMER_DIV);
  if (g_has_tsc_deadline)
    {
      lapic_lvt_timer_reg::get ()
          .from_value (0)
          .set_timer_mode (LVT_TIMER_MODE_TSC_DEADLINE)
          .set_vector (X86_VEC_LAPIC_TIMER)
          .write_to (&io);
      __asm__ __volatile__ ("mfence" ::: "memory");
      ia32_tsc_deadline_msr::get ().from_value (0).write_to (&msr);
    }
  else
    {
      lapic_lvt_timer_reg::get ()
          .from_value (0)
          .set_timer_mode (LVT_TIMER_MODE_ONESHOT)
          .set_vector (X86_VEC_LAPIC_TIMER)
          .write_to (&io);
      io.write<uint32_t> (0, LAPIC_REG_TIMER_INIT);
    }
}

void
lapic_shutdown_cpu () noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  lapic_timer_shutdown ();
  lapic_io io{};
  lapic_lvt_error_reg::get ()
      .from_value (0)
      .set_masked (1)
      .set_vector (X86_VEC_LAPIC_ERROR)
      .write_to (&io);
  lapic_svr_reg::get ()
      .from_value (0)
      .set_spurious_vector (X86_VEC_LAPIC_SPURIOUS)
      .write_to (&io);
}

void
lapic_eoi () noexcept
{
  const lapic_io io{};
  io.write<uint32_t> (0, LAPIC_REG_EOI);
}

lx_status_t
lapic_msi_init (uint32_t base_global_irq, uint32_t max_irqs) noexcept
{
  return g_lapic_msi.init (base_global_irq, max_irqs);
}

void
arch_send_ipi (const cpu_set &targets, ipi_reason reason) noexcept
{
  if (targets.empty ())
    {
      return;
    }

  const uint32_t bit = uint32_t{ 1 } << static_cast<uint32_t> (reason);
  const uint8_t vec = vector_for_ipi_reason (reason);

  targets.for_each (
      [bit] (cpu_id_t cid) noexcept
        {
          cpu_by_id (cid)->ipi_pending.fetch_or (bit,
                                                 ktl::memory_order_release);
        });

  ktl::atomic_thread_fence (ktl::memory_order_seq_cst);

  targets.for_each ([vec] (cpu_id_t cid) noexcept
                      { lapic_send_ipi_vector (g_cpu_apic_ids[cid], vec); });
}

[[noreturn]] void
arch_cpu_halt_offline () noexcept
{
  (void)arch_irq_save ();
  while (true)
    {
      __asm__ __volatile__ ("hlt" ::: "memory");
    }
}
