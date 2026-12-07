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

#ifndef LIB_ARCH_NOP_H
#define LIB_ARCH_NOP_H

#include <ktl/byte.h>
#include <string.h>
#include <lib/arch/riscv64/nop.h>
#include <lib/arch/x86/nop.h>
#include <lume/assert.h>

#include <stddef.h>
#include <ktl/span.h>

namespace arch
{

// Fills a range of instructions with archictecture-appropriate `nop`s.
// The function is templatized on a 'nop traits' struct that is expected to
// have the following static members:
//
// * `static constexpr ktl::array<ktl::span<const INT_TYPE, NUM>> NOP_PATTERNS`
//   giving an array of the arch-specific `nop` patterns in descending order of
//   of size, where INT_TYPE is of instruction width. Some architectures (such
//   x86 have several different `nop` instructions with different encoding
//   lengths. We require that the array is in descending order so we may use
//   the longer encodings first to minimize the total number of instructions
//   emitted, and drop down to smaller encodings when the longer instructions
//   no longer fit.
//
// The templating - with default parameters - here allows for the user to
// #include a single arch-agnostic header with the appropriate arch-specific
// logic - and also allows convenient testing of the specifics in each case.
//
template <typename NopTraits
#if defined(__x86_64__) || defined(__i386__)
          = x86_nop_traits
#elif defined(__riscv)
          = riscv_nop_traits
#endif
          >
void
nop_fill (ktl::span<ktl::byte> instructions)
{
  static_assert (!NopTraits::NOP_PATTERNS.empty ());
  static_assert (!NopTraits::NOP_PATTERNS[0].empty ());
  static constexpr size_t INSN_ALIGNMENT
      = sizeof (NopTraits::NOP_PATTERNS[0][0]);

  // Ensure that the final and smallest `nop` instruction length can always be
  // used for any range that meets our alignment requirements.
  static_assert (NopTraits::NOP_PATTERNS.back ().size_bytes () % INSN_ALIGNMENT
                 == 0);

  LX_ASSERT (reinterpret_cast<uintptr_t> (instructions.data ())
                 % INSN_ALIGNMENT
             == 0);
  LX_ASSERT (instructions.size () % INSN_ALIGNMENT == 0);

  for (const auto &nop : NopTraits::NOP_PATTERNS)
    {
      while (nop.size_bytes () <= instructions.size ())
        {
          memcpy (instructions.data (), nop.data (), nop.size_bytes ());
          instructions = instructions.subspan (nop.size_bytes ());
        }
      if (instructions.empty ())
        {
          break;
        }
    }
}

} // namespace arch

#endif // LIB_ARCH_NOP_H
