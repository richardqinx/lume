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

// Preserve CPU-less memory domains and remap firmware proximity IDs densely.

#include <arch/acpi_mem.h>

#include <string.h>

// ---- Published CPU affinity lookup ----

ktl::optional<uint8_t>
x86_numa_info::domain_for_apic (uint32_t apic_id) const noexcept
{
  for (size_t i = 0; i < cpu_count; ++i)
    {
      if (cpus[i].apic_id == apic_id)
        {
          return cpus[i].domain_id;
        }
    }

  return ktl::nullopt;
}

// ---- Boot-only SRAT discovery ----

lx::result<x86_numa_info>
x86_srat_discover_memory (const acpi_lite::acpi_srat_table *srat,
                          pmm_boot_map &map) noexcept
{
  using namespace acpi_lite;
  if (srat == nullptr || srat->header.length < sizeof (*srat))
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  const uint8_t *bytes = reinterpret_cast<const uint8_t *> (srat);
  if (!acpi_lite::acpi_checksum_valid (srat, srat->header.length)
      || srat->header.sig != acpi_srat_table::SIGNATURE)
    {
      return lx::error (LX_ERR_IO_DATA_INTEGRITY);
    }

  // Memory affinity is collected even for domains with no enabled CPU.
  // CPU records map firmware proximity IDs through the same dense-ID table.
  x86_numa_info info{};
  for (size_t offset = sizeof (*srat); offset < srat->header.length;)
    {
      if (srat->header.length - offset < sizeof (acpi_sub_table_header))
        {
          return lx::error (LX_ERR_INVALID_ARGS);
        }

      // Copy packed records after validating their advertised lengths.
      // Unknown SRAT entry types are skipped according to ACPI extensibility.
      acpi_sub_table_header header{};
      memcpy (&header, bytes + offset, sizeof (header));
      if (header.length < sizeof (header)
          || header.length > srat->header.length - offset)
        {
          return lx::error (LX_ERR_INVALID_ARGS);
        }

      uint32_t proximity_domain = 0;
      uint32_t apic_id = 0;
      bool is_cpu = false;
      if (header.type == ACPI_SRAT_TYPE_MEMORY_AFFINITY)
        {
          if (header.length < sizeof (acpi_srat_memory_affinity_entry))
            {
              return lx::error (LX_ERR_INVALID_ARGS);
            }
          acpi_srat_memory_affinity_entry entry{};
          memcpy (&entry, bytes + offset, sizeof (entry));
          if ((entry.flags & ACPI_SRAT_FLAG_ENABLED) != 0)
            {
              lx::result<uint8_t> domain
                  = map.domain_for (entry.proximity_domain);
              if (domain.is_error ())
                {
                  return domain.take_error ();
                }

              const uint64_t base = (uint64_t{ entry.base_address_high } << 32)
                                    | entry.base_address_low;
              const uint64_t length
                  = (uint64_t{ entry.length_high } << 32) | entry.length_low;
              if (length != 0)
                {
                  const lx_status_t status = map.add_affinity (
                      paddr_t{ base }, length, domain.value ());
                  if (status != LX_OK)
                    {
                      return lx::error (status);
                    }
                }
            }
        }
      else if (header.type == ACPI_SRAT_TYPE_PROCESSOR_AFFINITY)
        {
          if (header.length < sizeof (acpi_srat_processor_affinity_entry))
            {
              return lx::error (LX_ERR_INVALID_ARGS);
            }
          acpi_srat_processor_affinity_entry entry{};
          memcpy (&entry, bytes + offset, sizeof (entry));
          if ((entry.flags & ACPI_SRAT_FLAG_ENABLED) != 0)
            {
              proximity_domain = entry.proximity_domain ();
              apic_id = entry.apic_id;
              is_cpu = true;
            }
        }
      else if (header.type == ACPI_SRAT_TYPE_PROCESSOR_X2APIC_AFFINITY)
        {
          if (header.length
              < sizeof (acpi_srat_processor_x2apic_affinity_entry))
            {
              return lx::error (LX_ERR_INVALID_ARGS);
            }
          acpi_srat_processor_x2apic_affinity_entry entry{};
          memcpy (&entry, bytes + offset, sizeof (entry));
          if ((entry.flags & ACPI_SRAT_FLAG_ENABLED) != 0)
            {
              proximity_domain = entry.proximity_domain;
              apic_id = entry.x2apic_id;
              is_cpu = true;
            }
        }

      // Both processor entry formats converge on one direct CPU publication.
      if (is_cpu)
        {
          lx::result<uint8_t> domain = map.domain_for (proximity_domain);
          if (domain.is_error ())
            {
              return domain.take_error ();
            }

          if (info.cpu_count == info.cpus.size ())
            {
              return lx::error (LX_ERR_NO_RESOURCES);
            }

          if (info.domain_for_apic (apic_id).has_value ())
            {
              return lx::error (LX_ERR_ALREADY_EXISTS);
            }
          info.cpus[info.cpu_count++] = { apic_id, domain.value () };
        }
      offset += header.length;
    }

  return lx::ok (info);
}

lx::result<x86_numa_info>
x86_srat_discover_memory (const acpi_lite::acpi_parser_interface &parser,
                          pmm_boot_map &map) noexcept
{
  const acpi_lite::acpi_srat_table *srat
      = acpi_lite::get_table_by_type<acpi_lite::acpi_srat_table> (parser);
  if (srat == nullptr)
    {
      return lx::error (LX_ERR_NOT_FOUND);
    }

  return x86_srat_discover_memory (srat, map);
}
