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

#ifndef LIB_ARCH_INTERNAL_BITS_H
#define LIB_ARCH_INTERNAL_BITS_H

#include <stddef.h>
#include <lume/assert.h>

#include <ktl/type_traits.h>

namespace arch::internal
{

// Extracts the bit range [high_bit:low_bit] (inclusive) from a numerical input.
template <typename T>
constexpr inline T
extract_bits (size_t high_bit, size_t low_bit, T input)
{
  static_assert (ktl::is_integral_v<T>, "Require T to be an integral type.");
  LX_DEBUG_ASSERT_MSG (high_bit >= low_bit,
                       "High bit must be greater or equal to low bit.");
  LX_DEBUG_ASSERT_MSG (high_bit < (sizeof (T) * 8),
                       "Source value ends before high bit");

  const size_t bit_count
      = high_bit + 1 - low_bit; // +1 for inclusivity of the upper bound.
  using unsigned_type = ktl::make_unsigned_t<decltype (+input)>;
  const unsigned_type field
      = ~unsigned_type{ 0 } >> (sizeof (unsigned_type) * 8 - bit_count);
  return static_cast<T> ((static_cast<unsigned_type> (input) >> low_bit)
                         & field);
}

// Replaces the bits in range [high_bit:low_bit] (inclusive) with the new value `replacement`.
template <typename T>
constexpr inline T
update_bits (size_t high_bit, size_t low_bit, T input, T replacement)
{
  static_assert (ktl::is_integral_v<T>, "Require T to be an integral type.");
  LX_DEBUG_ASSERT_MSG (high_bit >= low_bit,
                       "High bit must be greater or equal to low bit.");
  LX_DEBUG_ASSERT_MSG (high_bit < (sizeof (T) * 8),
                       "Source value ends before high bit");

  const size_t bit_count
      = high_bit + 1 - low_bit; // +1 for inclusivity of the upper bound.
  using unsigned_type = ktl::make_unsigned_t<decltype (+input)>;
  const unsigned_type field
      = ~unsigned_type{ 0 } >> (sizeof (unsigned_type) * 8 - bit_count);
  LX_DEBUG_ASSERT_MSG (static_cast<unsigned_type> (replacement) <= field,
                       "Replacement value too large to fit in range.");
  const unsigned_type mask = field << low_bit;
  return static_cast<T> (
      (static_cast<unsigned_type> (input) & ~mask)
      | ((static_cast<unsigned_type> (replacement) << low_bit) & mask));
}

} // namespace arch::internal

#endif // LIB_ARCH_INTERNAL_BITS_H
