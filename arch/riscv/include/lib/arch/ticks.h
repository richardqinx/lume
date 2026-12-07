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

#ifndef LIB_ARCH_RISCV64_TARGET_TICKS_H
#define LIB_ARCH_RISCV64_TARGET_TICKS_H

// The assembler provides the `rdtime` mnemonic, so no macro is needed here.

#ifndef __ASSEMBLER__

#include <stdint.h>

namespace arch
{

// This is the C++ type that the `rdtime` instruction delivers.
// The kernel clock code converts this sample to monotonic ticks.
struct early_ticks
{
  uint64_t time;

  [[gnu::always_inline]] static early_ticks
  get ()
  {
    early_ticks sample;
    __asm__ volatile ("rdtime %0" : "=r"(sample.time));
    return sample;
  }

  static constexpr early_ticks
  zero ()
  {
    return { 0 };
  }
};

} // namespace arch

#endif // __ASSEMBLER__

#endif // LIB_ARCH_RISCV64_TARGET_TICKS_H
