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
 * Adapted from Fuchsia Zircon's kernel/range_check.h (MIT license).
 */
// Overflow-safe unsigned range containment, trimming, and intersection helpers.

#ifndef KBL_RANGE_CHECK_H
#define KBL_RANGE_CHECK_H

#include <ktl/algorithm.h>
#include <ktl/limits.h>
#include <ktl/type_traits.h>

namespace kbl
{

// Returns true if [offset, offset + len] does not wrap and lies completely
// inside [0, max].
template <typename O, typename L>
[[nodiscard]] constexpr bool
in_range (O offset, L len, O max) noexcept
{
  static_assert (ktl::is_unsigned_v<O>, "in_range requires unsigned type O");
  static_assert (ktl::is_unsigned_v<L>, "in_range requires unsigned type L");

  if (offset > max)
    {
      return false;
    }
  return len <= static_cast<O> (max - offset);
}

// Returns true if [offset, offset + len] does not wrap and lies completely
// inside [min, max].
template <typename O, typename L>
[[nodiscard]] constexpr bool
in_range (O offset, L len, O min, O max) noexcept
{
  static_assert (ktl::is_unsigned_v<O>, "in_range requires unsigned type O");
  static_assert (ktl::is_unsigned_v<L>, "in_range requires unsigned type L");

  if (min > max || offset < min)
    {
      return false;
    }
  return in_range (static_cast<O> (offset - min), len,
                   static_cast<O> (max - min));
}

// Trims [offset, offset + len] to [0, trim_to_len], storing the trimmed length
// in *len_out.  Returns false if offset + len wraps or offset > trim_to_len.
template <typename O, typename L>
[[nodiscard]] constexpr bool
trim_range (O offset, L len, O trim_to_len, L *len_out) noexcept
{
  static_assert (ktl::is_unsigned_v<O>, "trim_range requires unsigned type O");
  static_assert (ktl::is_unsigned_v<L>, "trim_range requires unsigned type L");

  *len_out = len;

  O end = 0;
  if (__builtin_add_overflow (offset, len, &end))
    {
      return false;
    }
  if (offset > trim_to_len)
    {
      return false;
    }
  if (end > trim_to_len)
    {
      *len_out = static_cast<L> (trim_to_len - offset);
    }
  return true;
}

// Returns true if two non-empty ranges [offset1, offset1 + len1) and
// [offset2, offset2 + len2) overlap (overflow-safe).
template <typename O, typename L>
[[nodiscard]] constexpr bool
intersects (O offset1, L len1, O offset2, L len2) noexcept
{
  static_assert (ktl::is_unsigned_v<O>, "intersects requires unsigned type O");
  static_assert (ktl::is_unsigned_v<L>, "intersects requires unsigned type L");

  if (len1 == 0 || len2 == 0)
    {
      return false;
    }

  if (offset1 <= offset2)
    {
      return static_cast<O> (offset2 - offset1) < len1;
    }
  return static_cast<O> (offset1 - offset2) < len2;
}

// Computes the overlap of [offset1, offset1 + len1) and
// [offset2, offset2 + len2), storing the result in *offset_out and *len_out.
// Returns false if the two ranges do not intersect.
template <typename O, typename L>
[[nodiscard]] constexpr bool
get_intersect (O offset1, L len1, O offset2, L len2, O *offset_out,
               L *len_out) noexcept
{
  static_assert (ktl::is_unsigned_v<O>,
                 "get_intersect requires unsigned type O");
  static_assert (ktl::is_unsigned_v<L>,
                 "get_intersect requires unsigned type L");

  if (!intersects (offset1, len1, offset2, len2))
    {
      return false;
    }

  if (offset1 < offset2)
    {
      *offset_out = offset2;
      *len_out
          = ktl::min<L> (static_cast<L> (len1 - (offset2 - offset1)), len2);
    }
  else
    {
      *offset_out = offset1;
      *len_out
          = ktl::min<L> (static_cast<L> (len2 - (offset1 - offset2)), len1);
    }
  return true;
}

} // namespace kbl

#endif // KBL_RANGE_CHECK_H
