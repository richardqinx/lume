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
// x86-64 multi-IOAPIC driver implementing Lume's irq_controller interface via
// lib/hwreg/bitfields.h and lib/hwreg/mmio.h.

#include <arch/apic.h>

#include <arch/trap.h>
#include <ktl/array.h>
#include <lib/hwreg/bitfields.h>
#include <lib/hwreg/mmio.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/irq_controller.h>
#include <lume/spin_lock.h>
#include <lume/thread_annotations.h>

namespace
{

constexpr uint32_t MAX_IOAPICS = 8;
constexpr uint32_t MAX_IOAPIC_ENTRIES = 128;

constexpr uint32_t IOAPIC_REG_SEL_OFF = 0x00;
constexpr uint32_t IOAPIC_REG_WIN_OFF = 0x10;
constexpr uint8_t IOAPIC_REG_VER = 0x01;

class ioapic_reg_sel : public hwreg::register_base<ioapic_reg_sel, uint32_t>
{
public:
  DEF_FIELD (7, 0, reg_index);

  static hwreg::register_addr<ioapic_reg_sel>
  get () noexcept
  {
    return { IOAPIC_REG_SEL_OFF };
  }
};

class ioapic_reg_win : public hwreg::register_base<ioapic_reg_win, uint32_t>
{
public:
  DEF_FIELD (31, 0, data);

  static hwreg::register_addr<ioapic_reg_win>
  get () noexcept
  {
    return { IOAPIC_REG_WIN_OFF };
  }
};

class ioapic_ver_reg : public hwreg::register_base<ioapic_ver_reg, uint32_t>
{
public:
  DEF_FIELD (23, 16, max_redir_entry);
  DEF_FIELD (7, 0, version);
};

class ioapic_rte_lo : public hwreg::register_base<ioapic_rte_lo, uint32_t>
{
public:
  DEF_BIT (16, masked);
  DEF_BIT (15, trigger_level);
  DEF_BIT (13, polarity_low);
  DEF_FIELD (7, 0, vector);
};

class ioapic_rte : public hwreg::register_base<ioapic_rte, uint64_t>
{
public:
  DEF_FIELD (63, 56, dest_apic_id);
  DEF_BIT (16, masked);
  DEF_BIT (15, trigger_level);
  DEF_BIT (13, polarity_low);
  DEF_FIELD (7, 0, vector);
};

class ioapic_controller final : public irq_controller
{
public:
  constexpr ioapic_controller () noexcept = default;

  [[nodiscard]] lx_status_t
  init (uintptr_t mmio_vaddr, uint32_t gsi_base, uint32_t num_entries) noexcept
  {
    uint32_t count = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      m_mmio_base = mmio_vaddr;
      m_gsi_base = gsi_base;

      ioapic_ver_reg ver{};
      ver.set_reg_value (read_reg_locked (IOAPIC_REG_VER));
      const uint32_t hw_entries = ver.max_redir_entry () + 1u;
      count = (num_entries != 0 && num_entries < hw_entries) ? num_entries
                                                             : hw_entries;
      if (count > MAX_IOAPIC_ENTRIES)
        {
          count = MAX_IOAPIC_ENTRIES;
        }
      m_num_entries = count;

      const uint32_t bsp_apic = x86_cpu_to_apic_id (0);
      ioapic_rte masked_rte{};
      masked_rte.set_masked (1);
      for (uint32_t pin = 0; pin < count; ++pin)
        {
          m_vectors[pin] = 0;
          m_dest_apic_id[pin] = bsp_apic;
          m_trigger[pin] = irq_trigger_mode::EDGE;
          m_polarity[pin] = irq_polarity::HIGH;
          m_masked[pin] = true;
          write_rte_locked (pin, masked_rte);
        }
      m_active = true;
    }

    set_domain ("x86-ioapic", gsi_base, count);
    const lx_status_t st = irq_register_controller (this);
    if (st != LX_OK)
      {
        m_active = false;
      }
    return st;
  }

  lx_status_t
  mask (uint32_t pin) noexcept override
  {
    if (pin >= m_num_entries)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    const auto lo_reg = static_cast<uint8_t> (0x10u + 2u * pin);
    ioapic_rte_lo lo{};
    lo.set_reg_value (read_reg_locked (lo_reg)).set_masked (1);
    write_reg_locked (lo_reg, lo.reg_value ());
    m_masked[pin] = true;
    return LX_OK;
  }

  lx_status_t
  unmask (uint32_t pin) noexcept override
  {
    if (pin >= m_num_entries)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    if (m_vectors[pin] == 0)
      {
        return LX_ERR_BAD_STATE;
      }
    const auto lo_reg = static_cast<uint8_t> (0x10u + 2u * pin);
    ioapic_rte_lo lo{};
    lo.set_reg_value (read_reg_locked (lo_reg)).set_masked (0);
    write_reg_locked (lo_reg, lo.reg_value ());
    m_masked[pin] = false;
    return LX_OK;
  }

  void
  eoi (uint32_t) noexcept override
  {
    lapic_eoi ();
  }

  lx_status_t
  disable_line (uint32_t pin) noexcept override
  {
    if (pin >= m_num_entries)
      {
        return LX_ERR_INVALID_ARGS;
      }

    uint8_t old_vec = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      const auto lo_reg = static_cast<uint8_t> (0x10u + 2u * pin);
      ioapic_rte_lo lo{};
      lo.set_reg_value (read_reg_locked (lo_reg)).set_masked (1);
      write_reg_locked (lo_reg, lo.reg_value ());
      old_vec = m_vectors[pin];
      m_vectors[pin] = 0;
      m_masked[pin] = true;
    }

    if (old_vec != 0)
      {
        x86_free_external_vector (old_vec);
      }
    return LX_OK;
  }

  lx_status_t
  enable_line (uint32_t pin) noexcept override
  {
    if (pin >= m_num_entries)
      {
        return LX_ERR_INVALID_ARGS;
      }

    uint8_t vec = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      vec = m_vectors[pin];
    }

    if (vec == 0)
      {
        const auto res = x86_alloc_external_vector (m_gsi_base + pin);
        if (res.is_error ())
          {
            return res.error_value ();
          }
        vec = res.value ();
      }

    irq_spin_lock_guard guard (&m_lock);
    m_vectors[pin] = vec;
    m_masked[pin] = false;
    const ioapic_rte rte = build_rte_locked (pin, false);
    write_rte_locked (pin, rte);
    return LX_OK;
  }

  lx_status_t
  configure (uint32_t pin, irq_trigger_mode mode,
             irq_polarity polarity) noexcept override
  {
    if (pin >= m_num_entries)
      {
        return LX_ERR_INVALID_ARGS;
      }
    irq_spin_lock_guard guard (&m_lock);
    m_trigger[pin] = mode;
    m_polarity[pin] = polarity;
    if (m_vectors[pin] != 0)
      {
        const auto lo_reg = static_cast<uint8_t> (0x10u + 2u * pin);
        ioapic_rte_lo lo{};
        lo.set_reg_value (read_reg_locked (lo_reg));
        const ioapic_rte rte = build_rte_locked (pin, lo.masked () != 0);
        write_rte_locked (pin, rte);
      }
    return LX_OK;
  }

  lx_status_t
  set_affinity (uint32_t pin, const cpu_set &targets) noexcept override
  {
    if (pin >= m_num_entries || targets.empty ())
      {
        return LX_ERR_INVALID_ARGS;
      }
    const auto first = targets.find_first ();
    if (!first)
      {
        return LX_ERR_INVALID_ARGS;
      }

    const uint32_t dest = x86_cpu_to_apic_id (*first);
    irq_spin_lock_guard guard (&m_lock);
    m_dest_apic_id[pin] = dest;
    if (m_vectors[pin] != 0)
      {
        const auto lo_reg = static_cast<uint8_t> (0x10u + 2u * pin);
        ioapic_rte_lo lo{};
        lo.set_reg_value (read_reg_locked (lo_reg));
        const ioapic_rte rte = build_rte_locked (pin, lo.masked () != 0);
        write_rte_locked (pin, rte);
      }
    return LX_OK;
  }

  lx_status_t
  resume_cpu () noexcept override
  {
    // IOAPIC is system-wide; restore all redirection table entries once on BSP
    // resume after platform S3 sleep.
    if (cur_cpu ()->cpu_id != 0)
      {
        return LX_OK;
      }
    irq_spin_lock_guard guard (&m_lock);
    if (!m_active)
      {
        return LX_OK;
      }
    for (uint32_t pin = 0; pin < m_num_entries; ++pin)
      {
        if (m_vectors[pin] != 0)
          {
            write_rte_locked (pin, build_rte_locked (pin, m_masked[pin]));
          }
        else
          {
            ioapic_rte masked_rte{};
            masked_rte.set_masked (1);
            write_rte_locked (pin, masked_rte);
          }
      }
    return LX_OK;
  }

private:
  [[nodiscard]] hwreg::register_mmio
  mmio () const noexcept
  {
    return hwreg::register_mmio (m_mmio_base);
  }

  uint32_t
  read_reg_locked (uint8_t reg) const noexcept TA_REQ (m_lock)
  {
    hwreg::register_mmio io = mmio ();
    ioapic_reg_sel::get ().from_value (0).set_reg_index (reg).write_to (&io);
    return ioapic_reg_win::get ().read_from (&io).data ();
  }

  void
  write_reg_locked (uint8_t reg, uint32_t val) const noexcept TA_REQ (m_lock)
  {
    hwreg::register_mmio io = mmio ();
    ioapic_reg_sel::get ().from_value (0).set_reg_index (reg).write_to (&io);
    ioapic_reg_win::get ().from_value (0).set_data (val).write_to (&io);
  }

  void
  write_rte_locked (uint32_t pin, ioapic_rte rte) const noexcept
      TA_REQ (m_lock)
  {
    const auto lo_reg = static_cast<uint8_t> (0x10u + 2u * pin);
    const auto hi_reg = static_cast<uint8_t> (lo_reg + 1u);
    const uint64_t final_val = rte.reg_value ();
    ioapic_rte masked_rte = rte;
    masked_rte.set_masked (1);

    // Mask low word first to avoid delivering half-programmed RTEs.
    write_reg_locked (lo_reg, static_cast<uint32_t> (masked_rte.reg_value ()));
    write_reg_locked (hi_reg, static_cast<uint32_t> (final_val >> 32));
    write_reg_locked (lo_reg, static_cast<uint32_t> (final_val));
  }

  ioapic_rte
  build_rte_locked (uint32_t pin, bool masked) const noexcept TA_REQ (m_lock)
  {
    ioapic_rte rte{};
    rte.set_vector (m_vectors[pin])
        .set_trigger_level (m_trigger[pin] == irq_trigger_mode::LEVEL ? 1 : 0)
        .set_polarity_low (m_polarity[pin] == irq_polarity::LOW ? 1 : 0)
        .set_masked (masked ? 1 : 0)
        .set_dest_apic_id (m_dest_apic_id[pin] & 0xffu);
    return rte;
  }

  irq_spin_lock m_lock;
  uintptr_t m_mmio_base = 0;
  uint32_t m_gsi_base = 0;
  uint32_t m_num_entries = 0;
  ktl::array<uint8_t, MAX_IOAPIC_ENTRIES> m_vectors TA_GUARDED (m_lock){};
  ktl::array<uint32_t, MAX_IOAPIC_ENTRIES>
      m_dest_apic_id TA_GUARDED (m_lock){};
  ktl::array<irq_trigger_mode, MAX_IOAPIC_ENTRIES>
      m_trigger TA_GUARDED (m_lock){};
  ktl::array<irq_polarity, MAX_IOAPIC_ENTRIES>
      m_polarity TA_GUARDED (m_lock){};
  ktl::array<bool, MAX_IOAPIC_ENTRIES> m_masked TA_GUARDED (m_lock){};
  bool m_active = false;
};

constinit ktl::array<ioapic_controller, MAX_IOAPICS> g_ioapics{};
constinit uint32_t g_ioapic_count = 0;

} // namespace

lx_status_t
ioapic_register (uintptr_t mmio_vaddr, uint32_t gsi_base,
                 uint32_t num_entries) noexcept
{
  if (mmio_vaddr == 0 || g_ioapic_count >= MAX_IOAPICS)
    {
      return LX_ERR_INVALID_ARGS;
    }

  const lx_status_t st
      = g_ioapics[g_ioapic_count].init (mmio_vaddr, gsi_base, num_entries);
  if (st != LX_OK)
    {
      return st;
    }

  g_ioapic_count++;
  return LX_OK;
}
