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

// Permanent linear RAM direct map for the 64-bit target.

#ifndef ARCH_PHYSMAP_H
#define ARCH_PHYSMAP_H

#include <uvm/types.h>

#include <lume/assert.h>

// Single-CPU boot publishes this immutable mapping before concurrent use.
inline constinit uintptr_t g_direct_map_base = 0;
inline constinit size_t g_direct_map_size = 0;

// Records the already-established mapping; page tables are set up by MD boot
// code. Requires page-aligned base and a nonempty, nonwrapping virtual range.
inline void
arch_physmap_init (uintptr_t base, size_t size) noexcept
{
  LX_ASSERT ((base & (PAGE_SIZE - 1)) == 0 && size != 0
             && base <= UINTPTR_MAX - (size - 1));

  g_direct_map_base = base;
  g_direct_map_size = size;
}

// Returns the direct-map pointer for RAM covered by the installed map.
// Lockless in all contexts; invalid physical addresses assert.
[[nodiscard]] inline void *
phys_to_virt (paddr_t pa) noexcept
{
  LX_ASSERT (pa.value () < g_direct_map_size);
  return reinterpret_cast<void *> (g_direct_map_base + pa.value ());
}

// Inverts phys_to_virt in all contexts. va must belong to the direct map.
[[nodiscard]] inline paddr_t
virt_to_phys (const void *va) noexcept
{
  const uintptr_t address = reinterpret_cast<uintptr_t> (va);
  LX_ASSERT (address >= g_direct_map_base
             && address - g_direct_map_base < g_direct_map_size);

  return paddr_t{ address - g_direct_map_base };
}

#endif // ARCH_PHYSMAP_H
