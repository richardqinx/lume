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
// Copyright 2020 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_TARGET_TICKS_H
#define LIB_ARCH_X86_TARGET_TICKS_H

#include <lib/arch/intrin.h>

#ifndef __ASSEMBLER__
#include <stdint.h>

namespace arch
{

// This is the C++ type that the assembly macro `sample_ticks` delivers.
// The kernel clock code converts this sample to monotonic ticks.
struct early_ticks
{
  uint64_t tsc;

  [[gnu::always_inline]] static early_ticks
  get ()
  {
    return { _rdtsc () };
  }
  [[gnu::always_inline]] static early_ticks
  zero ()
  {
    return { 0 };
  }
};

} // namespace arch

#else // clang-format off

// Delivers an arch::early_ticks value in %rax.  Clobbers %rdx.
// In 32-bit mode, delivers the value in %eax, %edx.
.macro sample_ticks
  rdtsc
#ifdef __x86_64__
  shl $32, %rdx
  or %rdx, %rax
#endif
.endm

#endif // clang-format on

#endif // LIB_ARCH_X86_TARGET_TICKS_H
