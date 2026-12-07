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
// Copyright 2023 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_RISCV64_TARGET_CACHE_H
#define LIB_ARCH_RISCV64_TARGET_CACHE_H

#ifndef __ASSEMBLER__
#include <lib/arch/riscv64/paging-traits.h>
#include <lume/assert.h>

#include <stddef.h>
#include <stdint.h>

namespace arch
{

// Ensures that the instruction and data caches are in coherence after the
// modification of provided address ranges. The caches are regarded as coherent
// - with respect to the ranges passed to sync_range() - only after the
// associated object is destroyed.
class global_cache_consistency_context
{
public:
  // Ensures consistency on destruction.
  ~global_cache_consistency_context ()
  {
    __asm__ volatile ("fence.i" ::: "memory");
  }

  // Records a virtual address range that should factor into consistency.
  void
  sync_range (uintptr_t, size_t)
  {
  }
};

inline void
invalidate_local_tlbs ()
{
  __asm__ volatile ("sfence.vma zero, zero" ::: "memory");
}

} // namespace arch

#endif // __ASSEMBLER__

#endif // LIB_ARCH_RISCV64_TARGET_CACHE_H
