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
// Alignment and rounding helpers for the Lume kernel.

#ifndef KBL_ALIGN_H
#define KBL_ALIGN_H

#include <ktl/bit.h>
#include <ktl/type_traits.h>

namespace kbl
{

// The alignment argument must be non-zero.
// Return the least multiple of alignment at or above val.  Unsigned operands
// select a result type at least as wide as either operand.  Unlike the
// bit-mask-only kernel macros, non-power-of-two alignments use division.
// The intermediate addition must fit when a non-wrapping result is required.
template <typename T, typename U,
          typename R = ktl::conditional_t<sizeof (T) >= sizeof (U), T, U>>
  requires (ktl::is_unsigned_v<T> && ktl::is_unsigned_v<U>)
[[nodiscard]] constexpr R
round_up (T val, U alignment) noexcept
{
  const R v = static_cast<R> (val);
  const R a = static_cast<R> (alignment);
  if (v == 0)
    {
      return 0;
    }
  if (ktl::has_single_bit (a))
    {
      return static_cast<R> ((v + (a - 1)) & ~(a - 1));
    }
  return static_cast<R> (((v + (a - 1)) / a) * a);
}

// Return the greatest multiple of nonzero alignment at or below val.
template <typename T, typename U,
          typename R = ktl::conditional_t<sizeof (T) >= sizeof (U), T, U>>
  requires (ktl::is_unsigned_v<T> && ktl::is_unsigned_v<U>)
[[nodiscard]] constexpr R
round_down (T val, U alignment) noexcept
{
  const R v = static_cast<R> (val);
  const R a = static_cast<R> (alignment);
  if (v == 0)
    {
      return 0;
    }
  if (ktl::has_single_bit (a))
    {
      return static_cast<R> (v & ~(a - 1));
    }
  return static_cast<R> ((v / a) * a);
}

// Test divisibility by a nonzero alignment, using a mask for powers of two.
template <typename T, typename U,
          typename R = ktl::conditional_t<sizeof (T) >= sizeof (U), T, U>>
  requires (ktl::is_unsigned_v<T> && ktl::is_unsigned_v<U>)
[[nodiscard]] constexpr bool
is_aligned (T val, U alignment) noexcept
{
  const R v = static_cast<R> (val);
  const R a = static_cast<R> (alignment);
  if (ktl::has_single_bit (a))
    {
      return (v & (a - 1)) == 0;
    }
  return (v % a) == 0;
}

// Alignment aliases with the same preconditions as round_up/round_down.
template <typename T, typename U,
          typename R = ktl::conditional_t<sizeof (T) >= sizeof (U), T, U>>
  requires (ktl::is_unsigned_v<T> && ktl::is_unsigned_v<U>)
[[nodiscard]] constexpr R
align_up (T val, U alignment) noexcept
{
  return round_up (val, alignment);
}

template <typename T, typename U,
          typename R = ktl::conditional_t<sizeof (T) >= sizeof (U), T, U>>
  requires (ktl::is_unsigned_v<T> && ktl::is_unsigned_v<U>)
[[nodiscard]] constexpr R
align_down (T val, U alignment) noexcept
{
  return round_down (val, alignment);
}

// Divide by a nonzero divisor, rounding a positive remainder upward.  The
// numerator's intermediate addition must fit for a non-wrapping result.
template <typename T, typename U,
          typename R = ktl::conditional_t<sizeof (T) >= sizeof (U), T, U>>
  requires (ktl::is_unsigned_v<T> && ktl::is_unsigned_v<U>)
[[nodiscard]] constexpr R
div_round_up (T dividend, U divisor) noexcept
{
  const R n = static_cast<R> (dividend);
  const R d = static_cast<R> (divisor);
  if (n == 0)
    {
      return 0;
    }
  return static_cast<R> ((n + (d - 1)) / d);
}

} // namespace kbl

#endif // KBL_ALIGN_H
