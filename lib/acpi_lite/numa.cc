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
 * Adapted from Fuchsia Zircon's acpi_lite/numa.cc (MIT license).
 */
// ACPI SRAT NUMA domain and CPU affinity parser.

#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/numa.h>
#include <lib/acpi_lite/structures.h>
#include <lume/status.h>
#include <stddef.h>
#include <stdint.h>

#include "binary_reader.h"

namespace acpi_lite
{

lx_status_t
enumerate_cpu_numa_pairs (
    const acpi_srat_table *const srat,
    const kbl::inline_function<void (const acpi_numa_domain &, uint32_t)>
        &callback)
{
  // Initialise the domains.
  static constexpr size_t MAX_NUMA_DOMAINS = 10;
  acpi_numa_domain domains[MAX_NUMA_DOMAINS];
  for (uint32_t i = 0; i < MAX_NUMA_DOMAINS; ++i)
    {
      domains[i] = acpi_numa_domain{
        .memory = {},
        .domain = i,
        .memory_count = 0,
      };
    }

  // First find all numa domains.
  binary_reader reader = binary_reader::from_payload_of_struct (srat);
  while (!reader.empty ())
    {
      const acpi_sub_table_header *sub_header
          = reader.read<acpi_sub_table_header> ();
      if (sub_header == nullptr)
        {
          return LX_ERR_INTERNAL;
        }
      // Ignore anything not ACPI_SRAT_TYPE_MEMORY_AFFINITY.
      if (sub_header->type != ACPI_SRAT_TYPE_MEMORY_AFFINITY)
        {
          continue;
        }
      const auto *mem = downcast<acpi_srat_memory_affinity_entry> (sub_header);
      if (mem == nullptr)
        {
          return LX_ERR_INTERNAL;
        }
      if ((mem->flags & ACPI_SRAT_FLAG_ENABLED) == 0)
        {
          continue;
        }
      // Ensure proximity domain is valid.
      if (mem->proximity_domain >= MAX_NUMA_DOMAINS)
        {
          return LX_ERR_NOT_SUPPORTED;
        }
      // Ensure we haven't seen too many entries for this domain.
      auto &domain = domains[mem->proximity_domain];
      if (domain.memory_count >= ACPI_MAX_NUMA_REGIONS)
        {
          return LX_ERR_NOT_SUPPORTED;
        }
      uint64_t base = (static_cast<uint64_t> (mem->base_address_high) << 32)
                      | mem->base_address_low;
      uint64_t length
          = (static_cast<uint64_t> (mem->length_high) << 32) | mem->length_low;
      domain.memory[domain.memory_count++]
          = { .base_address = base, .length = length };
    }

  // Then visit all cpu APIC IDs and provide the accompanying numa region.
  reader = binary_reader::from_payload_of_struct (srat);
  while (!reader.empty ())
    {
      const acpi_sub_table_header *sub_header
          = reader.read<acpi_sub_table_header> ();
      if (sub_header == nullptr)
        {
          return LX_ERR_INTERNAL;
        }
      if (sub_header->type == ACPI_SRAT_TYPE_PROCESSOR_AFFINITY)
        {
          const auto *cpu
              = downcast<acpi_srat_processor_affinity_entry> (sub_header);
          if (cpu == nullptr)
            {
              return LX_ERR_INTERNAL;
            }
          if ((cpu->flags & ACPI_SRAT_FLAG_ENABLED) == 0)
            {
              continue;
            }
          // Ensure the domain is in bounds.
          uint32_t domain = cpu->proximity_domain ();
          if (domain >= MAX_NUMA_DOMAINS)
            {
              return LX_ERR_INTERNAL;
            }
          callback (domains[domain], cpu->apic_id);
        }
      else if (sub_header->type == ACPI_SRAT_TYPE_PROCESSOR_X2APIC_AFFINITY)
        {
          const auto *cpu
              = downcast<acpi_srat_processor_x2apic_affinity_entry> (
                  sub_header);
          if (cpu == nullptr)
            {
              return LX_ERR_INTERNAL;
            }
          if ((cpu->flags & ACPI_SRAT_FLAG_ENABLED) == 0)
            {
              continue;
            }
          // Ensure it is in bounds.
          uint32_t domain = cpu->proximity_domain;
          if (domain >= MAX_NUMA_DOMAINS)
            {
              return LX_ERR_INTERNAL;
            }
          callback (domains[domain], cpu->x2apic_id);
        }
    }

  return LX_OK;
}

lx_status_t
enumerate_cpu_numa_pairs (
    const acpi_parser_interface &parser,
    const kbl::inline_function<void (const acpi_numa_domain &, uint32_t)>
        &callback)
{
  // Get the srat table.
  const acpi_srat_table *srat = get_table_by_type<acpi_srat_table> (parser);
  if (srat == nullptr)
    {
      return LX_ERR_NOT_FOUND;
    }
  return enumerate_cpu_numa_pairs (srat, callback);
}

} // namespace acpi_lite
