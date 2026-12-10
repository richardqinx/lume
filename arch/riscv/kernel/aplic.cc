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
// RISC-V64 AIA v1.0 S-mode APLIC driver supporting both Direct delivery mode
// (DM=0, IDC claimi) and MSI delivery mode (DM=1, forwarding to IMSIC).

#include <arch/aia.h>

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

// APLIC S-mode domain register offsets per RISC-V AIA v1.0 §4.5.
constexpr uint32_t APLIC_DOMAINCFG_OFF = 0x0000;
constexpr uint32_t APLIC_SOURCECFG_BASE = 0x0000; // + 4 * src (1..1023)
constexpr uint32_t APLIC_SETIENUM_OFF = 0x1edc;
constexpr uint32_t APLIC_CLRIENUM_OFF = 0x1fdc;
constexpr uint32_t APLIC_TARGET_BASE = 0x3000; // + 4 * src (1..1023)
constexpr uint32_t APLIC_IDC_BASE = 0x4000;    // + 0x20 * idc
constexpr uint32_t APLIC_IDC_STRIDE = 0x20;

// APLIC sourcecfg.SM encodings (AIA §4.5.3).
constexpr uint32_t APLIC_SM_INACTIVE = 0;
constexpr uint32_t APLIC_SM_EDGE1 = 4;  // Rising edge
constexpr uint32_t APLIC_SM_EDGE0 = 5;  // Falling edge
constexpr uint32_t APLIC_SM_LEVEL1 = 6; // Active-high level
constexpr uint32_t APLIC_SM_LEVEL0 = 7; // Active-low level

constexpr uint32_t APLIC_DEFAULT_PRIO = 1;
constexpr uint32_t APLIC_IDC_DELIVERY_DISABLED = 0;
constexpr uint32_t APLIC_IDC_DELIVERY_ENABLED = 1;
constexpr uint32_t APLIC_IDC_THRESHOLD_ALLOW_ALL = 0;

class aplic_domaincfg_reg
    : public hwreg::register_base<aplic_domaincfg_reg, uint32_t>
{
public:
  DEF_FIELD (31, 24, readonly_80);
  DEF_BIT (8, ie);
  DEF_BIT (2, dm);
  DEF_BIT (0, be);

  static hwreg::register_addr<aplic_domaincfg_reg>
  get () noexcept
  {
    return { APLIC_DOMAINCFG_OFF };
  }
};

class aplic_sourcecfg_reg
    : public hwreg::register_base<aplic_sourcecfg_reg, uint32_t>
{
public:
  DEF_BIT (10, delegate);
  DEF_FIELD (2, 0, sm);

  static hwreg::register_addr<aplic_sourcecfg_reg>
  get (uint32_t source) noexcept
  {
    return { APLIC_SOURCECFG_BASE + (4u * source) };
  }
};

class aplic_setienum_reg
    : public hwreg::register_base<aplic_setienum_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, source);

  static hwreg::register_addr<aplic_setienum_reg>
  get () noexcept
  {
    return { APLIC_SETIENUM_OFF };
  }
};

class aplic_clrienum_reg
    : public hwreg::register_base<aplic_clrienum_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, source);

  static hwreg::register_addr<aplic_clrienum_reg>
  get () noexcept
  {
    return { APLIC_CLRIENUM_OFF };
  }
};

class aplic_target_direct_reg
    : public hwreg::register_base<aplic_target_direct_reg, uint32_t>
{
public:
  DEF_FIELD (31, 18, hart_index);
  DEF_FIELD (7, 0, iprio);

  static hwreg::register_addr<aplic_target_direct_reg>
  get (uint32_t source) noexcept
  {
    return { APLIC_TARGET_BASE + (4u * source) };
  }
};

class aplic_target_msi_reg
    : public hwreg::register_base<aplic_target_msi_reg, uint32_t>
{
public:
  DEF_FIELD (31, 18, hart_index);
  DEF_FIELD (17, 12, guest_index);
  DEF_FIELD (10, 0, eiid);

  static hwreg::register_addr<aplic_target_msi_reg>
  get (uint32_t source) noexcept
  {
    return { APLIC_TARGET_BASE + (4u * source) };
  }
};

class aplic_idc_idelivery_reg
    : public hwreg::register_base<aplic_idc_idelivery_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, delivery);

  static hwreg::register_addr<aplic_idc_idelivery_reg>
  get (uint32_t idc) noexcept
  {
    return { APLIC_IDC_BASE + (APLIC_IDC_STRIDE * idc) + 0x00u };
  }
};

class aplic_idc_iforce_reg
    : public hwreg::register_base<aplic_idc_iforce_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, force);

  static hwreg::register_addr<aplic_idc_iforce_reg>
  get (uint32_t idc) noexcept
  {
    return { APLIC_IDC_BASE + (APLIC_IDC_STRIDE * idc) + 0x04u };
  }
};

class aplic_idc_ithreshold_reg
    : public hwreg::register_base<aplic_idc_ithreshold_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, threshold);

  static hwreg::register_addr<aplic_idc_ithreshold_reg>
  get (uint32_t idc) noexcept
  {
    return { APLIC_IDC_BASE + (APLIC_IDC_STRIDE * idc) + 0x08u };
  }
};

class aplic_idc_claimi_reg
    : public hwreg::register_base<aplic_idc_claimi_reg, uint32_t>
{
public:
  DEF_FIELD (25, 16, source_id);
  DEF_FIELD (7, 0, iprio);

  static hwreg::register_addr<aplic_idc_claimi_reg>
  get (uint32_t idc) noexcept
  {
    return { APLIC_IDC_BASE + (APLIC_IDC_STRIDE * idc) + 0x1cu };
  }
};

constexpr uint32_t
encode_source_mode (irq_trigger_mode mode, irq_polarity polarity) noexcept
{
  if (mode == irq_trigger_mode::EDGE)
    {
      return (polarity == irq_polarity::LOW) ? APLIC_SM_EDGE0 : APLIC_SM_EDGE1;
    }
  return (polarity == irq_polarity::LOW) ? APLIC_SM_LEVEL0 : APLIC_SM_LEVEL1;
}

class aplic_controller final : public irq_controller
{
public:
  constexpr aplic_controller () noexcept = default;

  void
  register_cpu_idc (cpu_id_t cpu_id, uint32_t idc_index) noexcept
  {
    LX_ASSERT (cpu_id < MAX_CPUS);
    m_cpu_idc[cpu_id] = idc_index;
    m_cpu_idc_valid[cpu_id] = true;
  }

  [[nodiscard]] lx_status_t
  init (uintptr_t mmio_vaddr, uint32_t num_sources, uint32_t base_global_irq,
        aplic_delivery_mode mode) noexcept
  {
    if (mmio_vaddr == 0 || num_sources == 0
        || num_sources > AIA_APLIC_MAX_SOURCES)
      {
        return LX_ERR_INVALID_ARGS;
      }

    {
      irq_spin_lock_guard guard (&m_lock);
      m_mmio_base = mmio_vaddr;
      m_num_sources = num_sources;
      m_mode = mode;

      hwreg::register_mmio io = mmio ();
      // Disable domain while resetting all sourcecfg/enable/target state.
      aplic_domaincfg_reg::get ()
          .from_value (0)
          .set_ie (0)
          .set_dm (mode == aplic_delivery_mode::MSI ? 1 : 0)
          .set_be (0)
          .write_to (&io);

      for (uint32_t src = 1; src <= num_sources; ++src)
        {
          aplic_clrienum_reg::get ().from_value (src).write_to (&io);
          aplic_sourcecfg_reg::get (src)
              .from_value (0)
              .set_sm (APLIC_SM_INACTIVE)
              .write_to (&io);
          m_source_mode[src] = APLIC_SM_LEVEL1;
          m_source_target_cpu[src] = 0;
          m_source_eiid[src] = 0;
          m_source_enabled[src] = false;
        }

      // Enable domain delivery in configured mode (little-endian).
      aplic_domaincfg_reg::get ()
          .from_value (0)
          .set_ie (1)
          .set_dm (mode == aplic_delivery_mode::MSI ? 1 : 0)
          .set_be (0)
          .write_to (&io);
      m_active = true;
    }

    set_domain (mode == aplic_delivery_mode::MSI ? "riscv-aplic-msi"
                                                 : "riscv-aplic-direct",
                base_global_irq, num_sources + 1u);
    const lx_status_t st = irq_register_controller (this);
    if (st != LX_OK)
      {
        irq_spin_lock_guard guard (&m_lock);
        m_active = false;
      }
    return st;
  }

  void
  handle_irq () noexcept
  {
    LX_DEBUG_ASSERT (arch_irqs_disabled ());
    LX_DEBUG_ASSERT (in_hard_irq ());

    const cpu_id_t cid = cur_cpu ()->cpu_id;
    LX_ASSERT (cid < MAX_CPUS && m_cpu_idc_valid[cid]);
    hwreg::register_mmio io = mmio ();
    const auto claim_addr = aplic_idc_claimi_reg::get (m_cpu_idc[cid]);

    while (true)
      {
        const uint32_t source = claim_addr.read_from (&io).source_id ();
        if (source == 0)
          {
            break;
          }
        if (source > m_num_sources) [[unlikely]]
          {
            irq_note_spurious (base_irq ());
            continue;
          }
        irq_dispatch_hwirq (this, source);
      }
  }

  // ---- irq_controller overrides ----

  lx_status_t
  mask (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq > m_num_sources)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    hwreg::register_mmio io = mmio ();
    aplic_clrienum_reg::get ().from_value (hwirq).write_to (&io);
    return LX_OK;
  }

  lx_status_t
  unmask (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq > m_num_sources)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    if (!m_source_enabled[hwirq])
      {
        return LX_ERR_BAD_STATE;
      }
    hwreg::register_mmio io = mmio ();
    aplic_setienum_reg::get ().from_value (hwirq).write_to (&io);
    return LX_OK;
  }

  void
  eoi (uint32_t) noexcept override
  {
    // APLIC Direct claimi and IMSIC stopei both clear pending on claim.
  }

  lx_status_t
  disable_line (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq > m_num_sources)
      {
        return LX_ERR_INVALID_ARGS;
      }

    uint32_t old_eiid = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      hwreg::register_mmio io = mmio ();
      aplic_clrienum_reg::get ().from_value (hwirq).write_to (&io);
      aplic_sourcecfg_reg::get (hwirq)
          .from_value (0)
          .set_sm (APLIC_SM_INACTIVE)
          .write_to (&io);
      m_source_enabled[hwirq] = false;
      old_eiid = m_source_eiid[hwirq];
      m_source_eiid[hwirq] = 0;
    }

    if (old_eiid != 0)
      {
        imsic_free_source_eiid (old_eiid);
      }
    return LX_OK;
  }

  lx_status_t
  enable_line (uint32_t hwirq) noexcept override
  {
    if (hwirq == 0 || hwirq > m_num_sources)
      {
        return LX_ERR_INVALID_ARGS;
      }

    cpu_id_t target_cpu = 0;
    uint32_t eiid = 0;
    aplic_delivery_mode mode = aplic_delivery_mode::DIRECT;
    {
      irq_spin_lock_guard guard (&m_lock);
      target_cpu = m_source_target_cpu[hwirq];
      eiid = m_source_eiid[hwirq];
      mode = m_mode;
    }

    if (mode == aplic_delivery_mode::MSI && eiid == 0)
      {
        const auto eiid_res
            = imsic_alloc_source_eiid (base_irq () + hwirq, target_cpu);
        if (eiid_res.is_error ())
          {
            return eiid_res.error_value ();
          }
        eiid = eiid_res.value ();
      }

    uint32_t hart_idx = 0;
    if (mode == aplic_delivery_mode::MSI)
      {
        const auto idx_res = imsic_cpu_hart_index (target_cpu);
        if (idx_res.is_error ())
          {
            imsic_free_source_eiid (eiid);
            return idx_res.error_value ();
          }
        hart_idx = idx_res.value ();
      }
    else
      {
        if (target_cpu >= MAX_CPUS || !m_cpu_idc_valid[target_cpu])
          {
            return LX_ERR_BAD_STATE;
          }
        hart_idx = m_cpu_idc[target_cpu];
      }

    irq_spin_lock_guard guard (&m_lock);
    m_source_eiid[hwirq] = eiid;
    m_source_enabled[hwirq] = true;

    hwreg::register_mmio io = mmio ();
    aplic_sourcecfg_reg::get (hwirq)
        .from_value (0)
        .set_sm (m_source_mode[hwirq])
        .write_to (&io);
    write_target_locked (hwirq, hart_idx, eiid);
    aplic_setienum_reg::get ().from_value (hwirq).write_to (&io);
    return LX_OK;
  }

  lx_status_t
  configure (uint32_t hwirq, irq_trigger_mode mode,
             irq_polarity polarity) noexcept override
  {
    if (hwirq == 0 || hwirq > m_num_sources)
      {
        return LX_ERR_INVALID_ARGS;
      }

    const uint32_t sm = encode_source_mode (mode, polarity);
    irq_spin_lock_guard guard (&m_lock);
    m_source_mode[hwirq] = sm;
    if (m_source_enabled[hwirq])
      {
        hwreg::register_mmio io = mmio ();
        aplic_sourcecfg_reg::get (hwirq).from_value (0).set_sm (sm).write_to (
            &io);
      }
    return LX_OK;
  }

  lx_status_t
  set_affinity (uint32_t hwirq, const cpu_set &targets) noexcept override
  {
    if (hwirq == 0 || hwirq > m_num_sources || targets.empty ())
      {
        return LX_ERR_INVALID_ARGS;
      }
    const auto first = targets.find_first ();
    if (!first || *first >= MAX_CPUS)
      {
        return LX_ERR_INVALID_ARGS;
      }
    const cpu_id_t new_cpu = *first;

    uint32_t eiid = 0;
    bool enabled = false;
    aplic_delivery_mode mode = aplic_delivery_mode::DIRECT;
    {
      irq_spin_lock_guard guard (&m_lock);
      eiid = m_source_eiid[hwirq];
      enabled = m_source_enabled[hwirq];
      mode = m_mode;
    }

    uint32_t hart_idx = 0;
    if (mode == aplic_delivery_mode::MSI)
      {
        if (enabled && eiid != 0)
          {
            const auto res = imsic_retarget_source_eiid (eiid, new_cpu);
            if (res.is_error ())
              {
                return res.error_value ();
              }
            hart_idx = res.value ();
          }
        else
          {
            const auto res = imsic_cpu_hart_index (new_cpu);
            if (res.is_error ())
              {
                return res.error_value ();
              }
            hart_idx = res.value ();
          }
      }
    else
      {
        if (!m_cpu_idc_valid[new_cpu])
          {
            return LX_ERR_INVALID_ARGS;
          }
        hart_idx = m_cpu_idc[new_cpu];
      }

    irq_spin_lock_guard guard (&m_lock);
    m_source_target_cpu[hwirq] = new_cpu;
    if (m_source_enabled[hwirq])
      {
        write_target_locked (hwirq, hart_idx, m_source_eiid[hwirq]);
      }
    return LX_OK;
  }

  void
  init_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    if (m_mode != aplic_delivery_mode::DIRECT)
      {
        return;
      }
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    LX_ASSERT (cid < MAX_CPUS && m_cpu_idc_valid[cid]);
    const uint32_t idc = m_cpu_idc[cid];
    hwreg::register_mmio io = mmio ();
    aplic_idc_iforce_reg::get (idc).from_value (0).write_to (&io);
    aplic_idc_ithreshold_reg::get (idc)
        .from_value (APLIC_IDC_THRESHOLD_ALLOW_ALL)
        .write_to (&io);
    aplic_idc_idelivery_reg::get (idc)
        .from_value (APLIC_IDC_DELIVERY_ENABLED)
        .write_to (&io);
  }

  void
  shutdown_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    if (m_mode != aplic_delivery_mode::DIRECT)
      {
        return;
      }
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    if (cid < MAX_CPUS && m_cpu_idc_valid[cid])
      {
        hwreg::register_mmio io = mmio ();
        aplic_idc_idelivery_reg::get (m_cpu_idc[cid])
            .from_value (APLIC_IDC_DELIVERY_DISABLED)
            .write_to (&io);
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
    init_cpu ();
    return LX_OK;
  }

private:
  [[nodiscard]] hwreg::register_mmio
  mmio () const noexcept
  {
    return hwreg::register_mmio (m_mmio_base);
  }

  void
  write_target_locked (uint32_t source, uint32_t hart_idx,
                       uint32_t eiid) const noexcept TA_REQ (m_lock)
  {
    hwreg::register_mmio io = mmio ();
    if (m_mode == aplic_delivery_mode::MSI)
      {
        aplic_target_msi_reg::get (source)
            .from_value (0)
            .set_hart_index (hart_idx)
            .set_guest_index (0)
            .set_eiid (eiid)
            .write_to (&io);
      }
    else
      {
        aplic_target_direct_reg::get (source)
            .from_value (0)
            .set_hart_index (hart_idx)
            .set_iprio (APLIC_DEFAULT_PRIO)
            .write_to (&io);
      }
  }

  irq_spin_lock m_lock;
  uintptr_t m_mmio_base = 0;
  uint32_t m_num_sources = 0;
  aplic_delivery_mode m_mode = aplic_delivery_mode::DIRECT;
  bool m_active TA_GUARDED (m_lock) = false;

  ktl::array<uint32_t, MAX_CPUS> m_cpu_idc{};
  ktl::array<bool, MAX_CPUS> m_cpu_idc_valid{};

  ktl::array<uint32_t, AIA_APLIC_MAX_SOURCES + 1>
      m_source_mode TA_GUARDED (m_lock){};
  ktl::array<cpu_id_t, AIA_APLIC_MAX_SOURCES + 1>
      m_source_target_cpu TA_GUARDED (m_lock){};
  ktl::array<uint32_t, AIA_APLIC_MAX_SOURCES + 1>
      m_source_eiid TA_GUARDED (m_lock){};
  ktl::array<bool, AIA_APLIC_MAX_SOURCES + 1>
      m_source_enabled TA_GUARDED (m_lock){};
};

constinit aplic_controller g_aplic{};

} // namespace

void
aplic_register_cpu_idc (cpu_id_t cpu_id, uint32_t idc_index) noexcept
{
  g_aplic.register_cpu_idc (cpu_id, idc_index);
}

lx_status_t
aplic_init (uintptr_t mmio_vaddr, uint32_t num_sources,
            uint32_t base_global_irq, aplic_delivery_mode mode) noexcept
{
  const lx_status_t st
      = g_aplic.init (mmio_vaddr, num_sources, base_global_irq, mode);
  if (st != LX_OK)
    {
      return st;
    }

  if (mode == aplic_delivery_mode::DIRECT)
    {
      riscv_register_external_irq_handler (&aplic_handle_irq);
    }
  return LX_OK;
}

void
aplic_handle_irq () noexcept
{
  g_aplic.handle_irq ();
}
