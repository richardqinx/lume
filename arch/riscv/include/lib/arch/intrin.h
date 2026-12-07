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

#ifndef LIB_ARCH_RISCV64_TARGET_INTRIN_H
#define LIB_ARCH_RISCV64_TARGET_INTRIN_H

// No intrinsics are used so far.  <riscv_vector.h> requires -m switches.

#ifndef __ASSEMBLER__

// Provide the machine-independent <lib/arch/intrin.h> API.

#include <stdint.h>

#ifdef __cplusplus

namespace arch
{

/// Yield the processor momentarily.  This should be used in busy waits.
inline void
yield ()
{
  __asm__ (".insn i 0x0f, 0, x0, x0, 0x010");
}

// TODO(https://fxbug.dev/42126965): Improve the docs on the barrier APIs, maybe rename/refine.

/// Synchronize all memory accesses of all kinds.
inline void
device_memory_barrier ()
{
  __asm__ ("fence iorw, iorw" ::: "memory");
}

/// Synchronize the ordering of all memory accesses wrt other CPUs.
inline void
thread_memory_barrier ()
{
  __asm__ ("fence iorw, iorw" ::: "memory");
}

/// Return the current CPU cycle count.
inline uint64_t
cycles ()
{
  uint64_t time;
  __asm__ volatile ("rdcycle %0" : "=r"(time));
  return time;
}

} // namespace arch

#endif // __cplusplus

#endif // !__ASSEMBLER__

#endif // LIB_ARCH_RISCV64_TARGET_INTRIN_H
