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
 * Adapted from Fuchsia Zircon's ffl/utility.h (BSD-style license).
 */
// Type traits, bit-position tags, and saturating integer casts for ffl.

#ifndef FFL_UTILITY_H
#define FFL_UTILITY_H

#include <ktl/limits.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ffl
{

static_assert (-1 == ~0, "ffl requires a two's complement architecture");

struct init_tag
{
};

template <size_t Ordinal> struct bit_pos
{
};

template <size_t FractionalBits> struct resolution_tag
{
};

template <size_t Place> inline constexpr auto TO_PLACE = bit_pos<Place>{};

template <typename T> struct integer_precision_type
{
  static_assert (sizeof (T) != sizeof (T),
                 "T must be a standard fixed-width integer type");
};

template <> struct integer_precision_type<int8_t>
{
  static constexpr size_t VALUE = 7;
};
template <> struct integer_precision_type<int16_t>
{
  static constexpr size_t VALUE = 15;
};
template <> struct integer_precision_type<int32_t>
{
  static constexpr size_t VALUE = 31;
};
template <> struct integer_precision_type<int64_t>
{
  static constexpr size_t VALUE = 63;
};
template <> struct integer_precision_type<uint8_t>
{
  static constexpr size_t VALUE = 8;
};
template <> struct integer_precision_type<uint16_t>
{
  static constexpr size_t VALUE = 16;
};
template <> struct integer_precision_type<uint32_t>
{
  static constexpr size_t VALUE = 32;
};
template <> struct integer_precision_type<uint64_t>
{
  static constexpr size_t VALUE = 64;
};

template <typename T>
inline constexpr size_t INTEGER_PRECISION = integer_precision_type<T>::VALUE;

template <bool Signed, size_t Precision, typename = void>
struct best_fitting_type;

template <size_t Precision>
struct best_fitting_type<true, Precision, ktl::enable_if_t<(Precision < 8)>>
{
  using type = int8_t;
};
template <size_t Precision>
struct best_fitting_type<true, Precision,
                         ktl::enable_if_t<(Precision >= 8 && Precision < 16)>>
{
  using type = int16_t;
};
template <size_t Precision>
struct best_fitting_type<true, Precision,
                         ktl::enable_if_t<(Precision >= 16 && Precision < 32)>>
{
  using type = int32_t;
};
template <size_t Precision>
struct best_fitting_type<true, Precision, ktl::enable_if_t<(Precision >= 32)>>
{
  using type = int64_t;
};

template <size_t Precision>
struct best_fitting_type<false, Precision, ktl::enable_if_t<(Precision <= 8)>>
{
  using type = uint8_t;
};
template <size_t Precision>
struct best_fitting_type<false, Precision,
                         ktl::enable_if_t<(Precision > 8 && Precision <= 16)>>
{
  using type = uint16_t;
};
template <size_t Precision>
struct best_fitting_type<false, Precision,
                         ktl::enable_if_t<(Precision > 16 && Precision <= 32)>>
{
  using type = uint32_t;
};
template <size_t Precision>
struct best_fitting_type<false, Precision, ktl::enable_if_t<(Precision > 32)>>
{
  using type = uint64_t;
};

template <bool Signed, size_t Precision>
using best_fitting = typename best_fitting_type<Signed, Precision>::type;

template <typename Reference, typename Integer>
using match_signed_or_unsigned
    = ktl::conditional_t<ktl::is_signed_v<Reference>,
                         ktl::make_signed_t<Integer>,
                         ktl::make_unsigned_t<Integer>>;

// Clamps `value` to the representable range of `Result`.
template <typename Result, typename Integer,
          ktl::enable_if_t<
              ktl::is_integral_v<Result> && ktl::is_integral_v<Integer>
                  && ktl::is_unsigned_v<Result> && ktl::is_signed_v<Integer>,
              int> = 0>
[[nodiscard]] constexpr Result
clamp_cast (Integer value) noexcept
{
  if (value <= 0)
    {
      return 0;
    }
  if constexpr (sizeof (Result) < sizeof (Integer))
    {
      constexpr auto max_val = ktl::numeric_limits<Result>::max ();
      if (value > static_cast<Integer> (max_val))
        {
          return max_val;
        }
    }
  return static_cast<Result> (value);
}

template <typename Result, typename Integer,
          ktl::enable_if_t<
              ktl::is_integral_v<Result> && ktl::is_integral_v<Integer>
                  && ktl::is_unsigned_v<Result> && ktl::is_unsigned_v<Integer>,
              int> = 1>
[[nodiscard]] constexpr Result
clamp_cast (Integer value) noexcept
{
  if constexpr (sizeof (Result) < sizeof (Integer))
    {
      constexpr auto max_val = ktl::numeric_limits<Result>::max ();
      if (value > max_val)
        {
          return max_val;
        }
    }
  return static_cast<Result> (value);
}

template <typename Result, typename Integer,
          ktl::enable_if_t<
              ktl::is_integral_v<Result> && ktl::is_integral_v<Integer>
                  && ktl::is_signed_v<Result> && ktl::is_unsigned_v<Integer>,
              int> = 2>
[[nodiscard]] constexpr Result
clamp_cast (Integer value) noexcept
{
  if constexpr (sizeof (Result) <= sizeof (Integer))
    {
      constexpr auto max_val = ktl::numeric_limits<Result>::max ();
      if (value > static_cast<Integer> (max_val))
        {
          return max_val;
        }
    }
  return static_cast<Result> (value);
}

template <typename Result, typename Integer,
          ktl::enable_if_t<
              ktl::is_integral_v<Result> && ktl::is_integral_v<Integer>
                  && ktl::is_signed_v<Result> && ktl::is_signed_v<Integer>,
              int> = 3>
[[nodiscard]] constexpr Result
clamp_cast (Integer value) noexcept
{
  if constexpr (sizeof (Result) < sizeof (Integer))
    {
      constexpr auto min_val = ktl::numeric_limits<Result>::min ();
      constexpr auto max_val = ktl::numeric_limits<Result>::max ();
      if (value < min_val)
        {
          return min_val;
        }
      if (value > max_val)
        {
          return max_val;
        }
    }
  return static_cast<Result> (value);
}

} // namespace ffl

#endif // FFL_UTILITY_H
