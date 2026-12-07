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
// Copyright 2017 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_TARGET_INTRIN_H
#define LIB_ARCH_X86_TARGET_INTRIN_H

#ifndef __ASSEMBLER__
#include <stddef.h>
#include <stdint.h>

// Provide the standard Intel x86 intrinsics API via the compiler headers.

#if !defined(__clang__)
// GCC's <x86intrin.h> indirectly includes its <mm_malloc.h>, which
// is useless to us but requires an <errno.h> with declarations.
#define _MM_MALLOC_H_INCLUDED
#endif

#include <immintrin.h>
#include <x86intrin.h>

#ifdef __cplusplus

// Provide the machine-independent <lib/arch/intrin.h> API.

namespace arch
{

/// Yield the processor momentarily.  This should be used in busy waits.
inline void
yield ()
{
  _mm_pause ();
}

// TODO(https://fxbug.dev/42126965): Improve the docs on the barrier APIs, maybe rename/refine.

/// Synchronize all memory accesses of all kinds.
inline void
device_memory_barrier ()
{
  __asm__ volatile ("mfence" ::: "memory");
}

/// Synchronize the ordering of all memory accesses wrt other CPUs.
inline void
thread_memory_barrier ()
{
  device_memory_barrier ();
}

// Force the processor to complete all modifications to register state and
// memory by previous instructions (including draining any buffered writes)
// before the next instruction is fetched.
inline void
serialize_instructions ()
{
  // [intel/vol3]: 8.3  Serializing Instructions.
  // [amd/vol2]: 7.6.4  Serializing Instructions.
  //
  // `cpuid` is a serializaing instruction.
  uintptr_t rax = 0;
  __asm__ volatile ("cpuid" : "+a"(rax) : : "rbx", "rcx", "rdx");
}

/// Return the current CPU cycle count.
inline uint64_t
cycles ()
{
  return _rdtsc ();
}

} // namespace arch

#endif // __cplusplus

#endif // !__ASSEMBLER__

#endif // LIB_ARCH_X86_TARGET_INTRIN_H
