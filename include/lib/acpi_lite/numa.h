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
 * Adapted from Fuchsia Zircon's acpi_lite/numa.h (MIT license).
 */
// ACPI SRAT NUMA domain and CPU affinity enumeration.

#ifndef ACPI_LITE_NUMA_H
#define ACPI_LITE_NUMA_H

#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/structures.h>
#include <kbl/inline_function.h>
#include <lume/status.h>
#include <stdint.h>

namespace acpi_lite
{

inline constexpr uint8_t ACPI_MAX_NUMA_REGIONS = 5;

// A region of memory associated with a NUMA domain.
struct acpi_numa_region
{
  uint64_t base_address;
  uint64_t length;
};

// One proximity domain, with a bounded collection of its memory regions.
struct acpi_numa_domain
{
  acpi_numa_region memory[ACPI_MAX_NUMA_REGIONS];
  uint32_t domain;
  uint8_t memory_count;
};

// Parses the ACPI SRAT table and invokes `callback (domain, apic_id)` for each
// enabled processor (Local APIC or x2APIC) paired with its NUMA domain.
lx_status_t enumerate_cpu_numa_pairs (
    const acpi_srat_table *srat,
    const kbl::inline_function<void (const acpi_numa_domain &, uint32_t)>
        &callback);

// Parses the ACPI SRAT table and invokes `callback (domain, apic_id)` for each
// enabled processor (Local APIC or x2APIC) paired with its NUMA domain.
lx_status_t enumerate_cpu_numa_pairs (
    const acpi_parser_interface &parser,
    const kbl::inline_function<void (const acpi_numa_domain &, uint32_t)>
        &callback);

} // namespace acpi_lite

#endif // ACPI_LITE_NUMA_H
