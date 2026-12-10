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
// x86-64 ACPI MADT interrupt controller discovery and ISA override driver
// built on lib/acpi_lite.

#include <arch/acpi_irq.h>

#include <arch/apic.h>
#include <lib/acpi_lite/apic.h>
#include <lib/acpi_lite/structures.h>
#include <lume/irq.h>
#include <lume/klog.h>

namespace
{

constexpr uint8_t ACPI_MADT_BUS_ISA = 0;

constinit x86_madt_irq_info g_madt_info{};

[[nodiscard]] lx::result<irq_polarity>
decode_isa_polarity (uint16_t flags) noexcept
{
  switch (flags & acpi_lite::ACPI_MADT_FLAG_POLARITY_MASK)
    {
    case acpi_lite::ACPI_MADT_FLAG_POLARITY_CONFORMS:
    case acpi_lite::ACPI_MADT_FLAG_POLARITY_HIGH:
      return lx::ok (irq_polarity::HIGH);
    case acpi_lite::ACPI_MADT_FLAG_POLARITY_LOW:
      return lx::ok (irq_polarity::LOW);
    default:
      return lx::error (LX_ERR_IO_DATA_INTEGRITY);
    }
}

[[nodiscard]] lx::result<irq_trigger_mode>
decode_isa_trigger (uint16_t flags) noexcept
{
  switch (flags & acpi_lite::ACPI_MADT_FLAG_TRIGGER_MASK)
    {
    case acpi_lite::ACPI_MADT_FLAG_TRIGGER_CONFORMS:
    case acpi_lite::ACPI_MADT_FLAG_TRIGGER_EDGE:
      return lx::ok (irq_trigger_mode::EDGE);
    case acpi_lite::ACPI_MADT_FLAG_TRIGGER_LEVEL:
      return lx::ok (irq_trigger_mode::LEVEL);
    default:
      return lx::error (LX_ERR_IO_DATA_INTEGRITY);
    }
}

} // namespace

lx::result<x86_madt_irq_info>
x86_madt_parse (const acpi_lite::acpi_parser_interface &parser) noexcept
{
  const auto *madt
      = acpi_lite::get_table_by_type<acpi_lite::acpi_madt_table> (parser);
  if (madt == nullptr)
    {
      return lx::error (LX_ERR_NOT_FOUND);
    }

  x86_madt_irq_info info{};
  info.lapic_mmio_paddr = madt->local_int_controller_address;
  info.has_legacy_pic
      = (madt->flags & acpi_lite::ACPI_MADT_TABLE_FLAG_PCAT_COMPAT) != 0;

  lx_status_t st = acpi_lite::enumerate_local_apic_addr_overrides (
      parser,
      [&info] (const acpi_lite::acpi_madt_local_apic_addr_override_entry &e)
          -> lx_status_t
        {
          info.lapic_mmio_paddr = e.local_apic_address;
          return LX_OK;
        });
  if (st != LX_OK)
    {
      return lx::error (st);
    }

  st = acpi_lite::enumerate_processor_local_apics (
      parser,
      [&info] (const acpi_lite::acpi_madt_local_apic_entry &e) -> lx_status_t
        {
          if (info.cpu_count < MAX_CPUS)
            {
              info.cpu_apic_ids[info.cpu_count] = e.apic_id;
              info.cpu_count++;
            }
          return LX_OK;
        });
  if (st != LX_OK)
    {
      return lx::error (st);
    }

  st = acpi_lite::enumerate_processor_local_x2apics (
      parser,
      [&info] (const acpi_lite::acpi_madt_local_x2apic_entry &e) -> lx_status_t
        {
          if (info.cpu_count < MAX_CPUS)
            {
              info.cpu_apic_ids[info.cpu_count] = e.x2apic_id;
              info.cpu_count++;
            }
          return LX_OK;
        });
  if (st != LX_OK)
    {
      return lx::error (st);
    }

  st = acpi_lite::enumerate_io_apics (
      parser,
      [&info] (const acpi_lite::acpi_madt_io_apic_entry &e) -> lx_status_t
        {
          if (info.ioapic_count >= X86_MAX_MADT_IOAPICS)
            {
              return LX_ERR_NO_RESOURCES;
            }
          info.ioapics[info.ioapic_count] = {
            .id = e.io_apic_id,
            .gsi_base = e.global_system_interrupt_base,
            .mmio_paddr = e.io_apic_address,
          };
          info.ioapic_count++;
          return LX_OK;
        });
  if (st != LX_OK)
    {
      return lx::error (st);
    }

  st = acpi_lite::enumerate_io_apic_isa_overrides (
      parser,
      [&info] (const acpi_lite::acpi_madt_int_source_override_entry &e)
          -> lx_status_t
        {
          if (e.bus != ACPI_MADT_BUS_ISA)
            {
              return LX_OK;
            }
          if (info.isa_override_count >= X86_MAX_ISA_OVERRIDES)
            {
              return LX_ERR_NO_RESOURCES;
            }
          const auto pol = decode_isa_polarity (e.flags);
          if (pol.is_error ())
            {
              return pol.error_value ();
            }
          const auto trig = decode_isa_trigger (e.flags);
          if (trig.is_error ())
            {
              return trig.error_value ();
            }
          info.isa_overrides[info.isa_override_count] = {
            .isa_irq = e.source,
            .gsi = e.global_sys_interrupt,
            .trigger = trig.value (),
            .polarity = pol.value (),
          };
          info.isa_override_count++;
          return LX_OK;
        });
  if (st != LX_OK)
    {
      return lx::error (st);
    }

  return lx::ok (info);
}

x86_isa_irq_route
x86_isa_irq_to_gsi (const x86_madt_irq_info &info, uint8_t isa_irq) noexcept
{
  for (uint32_t i = 0; i < info.isa_override_count; ++i)
    {
      const auto &ov = info.isa_overrides[i];
      if (ov.isa_irq == isa_irq)
        {
          return {
            .gsi = ov.gsi,
            .trigger = ov.trigger,
            .polarity = ov.polarity,
          };
        }
    }
  return {
    .gsi = isa_irq,
    .trigger = irq_trigger_mode::EDGE,
    .polarity = irq_polarity::HIGH,
  };
}

x86_isa_irq_route
x86_lookup_isa_irq (uint8_t isa_irq) noexcept
{
  return x86_isa_irq_to_gsi (g_madt_info, isa_irq);
}

lx_status_t
x86_madt_init_irqs (const acpi_lite::acpi_parser_interface &parser,
                    kbl::inline_function<uintptr_t (uint64_t)> phys_to_virt,
                    bool use_x2apic, bool has_tsc_deadline,
                    uint64_t bus_freq_hz, uint32_t msi_base_irq,
                    uint32_t msi_count) noexcept
{
  if (!phys_to_virt)
    {
      return LX_ERR_INVALID_ARGS;
    }

  const auto parsed = x86_madt_parse (parser);
  if (parsed.is_error ())
    {
      return parsed.error_value ();
    }
  const x86_madt_irq_info &info = parsed.value ();
  g_madt_info = info;

  if (info.has_legacy_pic)
    {
      x86_pic8259_disable ();
    }

  for (uint32_t i = 0; i < info.cpu_count; ++i)
    {
      x86_register_apic_id (i, info.cpu_apic_ids[i]);
    }

  const uintptr_t lapic_vaddr
      = use_x2apic ? 0 : phys_to_virt (info.lapic_mmio_paddr);
  if (!use_x2apic && lapic_vaddr == 0)
    {
      return LX_ERR_INVALID_ARGS;
    }
  lapic_init_early (lapic_vaddr, use_x2apic, has_tsc_deadline, bus_freq_hz);
  lapic_init_cpu ();

  for (uint32_t i = 0; i < info.ioapic_count; ++i)
    {
      const uintptr_t vaddr = phys_to_virt (info.ioapics[i].mmio_paddr);
      if (vaddr == 0)
        {
          return LX_ERR_INVALID_ARGS;
        }
      const lx_status_t st
          = ioapic_register (vaddr, info.ioapics[i].gsi_base, 0);
      if (st != LX_OK)
        {
          KLOG_ERR (
              "x86_madt: failed to register IOAPIC id=%u gsi_base=%u: %d",
              info.ioapics[i].id, info.ioapics[i].gsi_base, st);
          return st;
        }
    }

  for (uint32_t i = 0; i < info.isa_override_count; ++i)
    {
      const auto &ov = info.isa_overrides[i];
      const lx_status_t st = irq_configure (ov.gsi, ov.trigger, ov.polarity);
      if (st != LX_OK)
        {
          KLOG_ERR ("x86_madt: failed to configure ISA override irq=%u -> "
                    "gsi=%u: %d",
                    ov.isa_irq, ov.gsi, st);
          return st;
        }
    }

  if (msi_count > 0)
    {
      const lx_status_t st = lapic_msi_init (msi_base_irq, msi_count);
      if (st != LX_OK)
        {
          return st;
        }
    }

  return LX_OK;
}
