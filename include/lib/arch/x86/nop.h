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

#ifndef LIB_ARCH_X86_NOP_H
#define LIB_ARCH_X86_NOP_H

#include <stdint.h>
#include <ktl/array.h>
#include <stddef.h>
#include <ktl/span.h>

namespace arch
{

// Encodes information on x86 `nop` instructions.
// See <lib/arch/nop.h> for expectations for
// the static members of this struct.
struct x86_nop_traits
{
  // [intel/vol3]: Table 4-12.  Recommended Multi-Byte Sequence of NOP Instruction.
  // [amd/sog/17h]: 2.8.3.1   Encoding Padding for Loop Alignment.
  // clang-format off
  static constexpr uint8_t NOP1[]  = {0x90};
  static constexpr uint8_t NOP2[]  = {0x66, 0x90};
  static constexpr uint8_t NOP3[]  = {0x0f, 0x1f, 0x00};
  static constexpr uint8_t NOP4[]  = {0x0f, 0x1f, 0x40, 0x00};
  static constexpr uint8_t NOP5[]  = {0x0f, 0x1f, 0x44, 0x00, 0x00};
  static constexpr uint8_t NOP6[]  = {0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00};
  static constexpr uint8_t NOP7[]  = {0x0f, 0x1f, 0x80, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP8[]  = {0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP9[]  = {0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP10[] = {0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP11[] = {0x66, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP12[] = {0x66, 0x66, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP13[] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP14[] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  static constexpr uint8_t NOP15[] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
  // clang-format on

  // Expected to be in descending order of size.
  static constexpr ktl::array<ktl::span<const uint8_t>, 15> NOP_PATTERNS = { {
      { NOP15 },
      { NOP14 },
      { NOP13 },
      { NOP12 },
      { NOP11 },
      { NOP10 },
      { NOP9 },
      { NOP8 },
      { NOP7 },
      { NOP6 },
      { NOP5 },
      { NOP4 },
      { NOP3 },
      { NOP2 },
      { NOP1 },
  } };
};

} // namespace arch

#endif // LIB_ARCH_X86_NOP_H
