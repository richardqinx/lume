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

// Physical address, protection, and allocation vocabulary shared by MI and MD.

#ifndef UVM_TYPES_H
#define UVM_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include <kbl/enum_bits.h>
#include <kbl/strong_int.h>
#include <lume/compiler.h>

// ---- Physical memory geometry ----

inline constexpr size_t PAGE_SHIFT = 12;
inline constexpr size_t PAGE_SIZE = 4096;
inline constexpr size_t MAX_PHYSSEGS = 64;
inline constexpr size_t MAX_NUMA_DOMAINS = 8;
inline constexpr uint8_t PMM_MAX_ORDER = 10;
inline constexpr size_t PMM_NUM_ORDERS = PMM_MAX_ORDER + 1;

// Distinct address and frame-number types prevent accidental unit mixing.
KBL_DEFINE_STRONG_INT (paddr_t, uintptr_t);
KBL_DEFINE_STRONG_INT (vaddr_t, uintptr_t);
KBL_DEFINE_STRONG_INT (pfn_t, uint64_t);

// Returns the frame containing pa; an offset within the page is discarded.
[[nodiscard]] constexpr pfn_t
paddr_to_pfn (paddr_t pa) noexcept
{
  return pfn_t{ pa.value () >> PAGE_SHIFT };
}

// Returns the base address of a representable physical frame.
[[nodiscard]] constexpr paddr_t
pfn_to_paddr (pfn_t pfn) noexcept
{
  return paddr_t{ static_cast<uintptr_t> (pfn.value () << PAGE_SHIFT) };
}

// Tests physical page alignment. These conversion helpers are context-free.
[[nodiscard]] constexpr bool
is_page_aligned (paddr_t pa) noexcept
{
  return (pa.value () & (PAGE_SIZE - 1)) == 0;
}

// ---- Mapping and allocation policy ----

// Access permissions requested by MI callers and enforced by pmap.
enum class LX_FLAG_ENUM vm_prot : uint8_t
{
  NONE = 0,
  READ = 1u << 0,
  WRITE = 1u << 1,
  EXEC = 1u << 2,
};
KBL_ENABLE_ENUM_BITS (vm_prot)

// RAM uses WRITE_BACK, matching its permanent direct-map alias. Device MMIO
// lives outside PMM physsegs and uses an appropriate device cache attribute.
enum class cache_mode : uint8_t
{
  WRITE_BACK,
  WRITE_COMBINE,
  WRITE_THROUGH,
  UNCACHED,
};

// SLEEP requires can_sleep (); NOSLEEP fails immediately on exhaustion.
// NONE is nonblocking. SLEEP and NOSLEEP are mutually exclusive.
enum class LX_FLAG_ENUM alloc_flags : uint32_t
{
  NONE = 0,
  SLEEP = 1u << 0,
  NOSLEEP = 1u << 1,
  ZERO = 1u << 2,
};
KBL_ENABLE_ENUM_BITS (alloc_flags)

#endif // UVM_TYPES_H
