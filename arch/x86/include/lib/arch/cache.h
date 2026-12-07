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
// Copyright 2021 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_TARGET_CACHE_H
#define LIB_ARCH_X86_TARGET_CACHE_H

#include <stddef.h>
#include <stdint.h>

#include "intrin.h"

namespace arch
{

// Ensures that the instruction and data caches are in coherence after the
// modification of provided address ranges. The caches are regarded as coherent
// - with respect to the ranges passed to sync_range() - only after the
// associated object is destroyed.
struct global_cache_consistency_context
{
  // Ensures consistency on destruction.
  ~global_cache_consistency_context ()
  {
    // [amd/vol2]: 7.6.1  Cache Organization and Operation.
    // AMD documents that the processor will do its own checking and flushing of
    // the instruction cache, so that software need not take any action.
    //
    // [intel/vol3]: 8.1.3  Handling Self- and Cross-Modifying Code.
    // Intel recommends executing a serializing instruction after any self- or
    // cross-modification.
    serialize_instructions ();
  }

  // Records a virtual address range that should factor into consistency.
  void
  sync_range (uintptr_t, size_t)
  {
    // No action required. See comment above.
  }
};

} // namespace arch
#endif // LIB_ARCH_X86_TARGET_CACHE_H
