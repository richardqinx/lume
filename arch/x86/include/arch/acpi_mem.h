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

// SRAT memory tagging and CPU affinity; boot firmware supplies usable RAM.

#ifndef ARCH_X86_ACPI_MEM_H
#define ARCH_X86_ACPI_MEM_H

#include <lib/acpi_lite/acpi_lite.h>
#include <uvm/pmm.h>

// Enabled Local APIC/x2APIC processor and its dense PMM NUMA domain.
struct x86_cpu_numa_pair
{
  uint32_t apic_id = 0;
  uint8_t domain_id = 0;
};

// Boot-built CPU affinity snapshot. Memory affinity, including CPU-less
// domains, is appended independently to pmm_boot_map during discovery.
struct x86_numa_info
{
  ktl::array<x86_cpu_numa_pair, MAX_CPUS> cpus{};
  size_t cpu_count = 0;

  // Lockless lookup after boot publication; absence is not an error.
  [[nodiscard]] ktl::optional<uint8_t>
  domain_for_apic (uint32_t apic_id) const noexcept;
};

// Single-CPU boot discovery. srat must cover its advertised table length.
// Returns a CPU snapshot and appends memory affinity, or a table/range/
// capacity error. On error, discard the partially collected map.
[[nodiscard]] lx::result<x86_numa_info>
x86_srat_discover_memory (const acpi_lite::acpi_srat_table *srat,
                          pmm_boot_map &map) noexcept;

// Finds SRAT through the existing ACPI parser, then applies the same contract.
// Returns NOT_FOUND when the parser has no SRAT table.
[[nodiscard]] lx::result<x86_numa_info>
x86_srat_discover_memory (const acpi_lite::acpi_parser_interface &parser,
                          pmm_boot_map &map) noexcept;

#endif // ARCH_X86_ACPI_MEM_H
