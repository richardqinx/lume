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
 * Adapted from Fuchsia Zircon's ffl/saturating_arithmetic.h (BSD-style
 * license).
 */
// Saturating integer add, subtract, and multiply operations for ffl.

#ifndef FFL_SATURATING_ARITHMETIC_H
#define FFL_SATURATING_ARITHMETIC_H

#include <lib/ffl/utility.h>
#include <ktl/declval.h>
#include <ktl/limits.h>
#include <ktl/type_traits.h>

namespace ffl
{

// Tag type to specify the result type of saturating arithmetic functions.
template <typename Result> struct result_as_type
{
};

// Provides an instance of the tag type above to streamline function call
// expressions.
template <typename Result>
inline constexpr auto RESULT_AS = result_as_type<Result>{};

namespace internal
{

template <typename T, typename U, typename Result, typename Alternate>
using result_type = ktl::conditional_t<(sizeof (T) > sizeof (Result)
                                        || sizeof (U) > sizeof (Result)),
                                       Alternate, Result>;

} // namespace internal

// Returns the saturated result of addition on the given integer values. By
// default, the type of the result is deduced from the argument types using the
// normal integer promotion rules. The default can be overridden by passing
// RESULT_AS<type> as the final argument.
template <typename T, typename U,
          typename Result = decltype (ktl::declval<T> () + ktl::declval<U> ())>
[[nodiscard]] constexpr Result
saturate_add (T a, U b, result_as_type<Result> = RESULT_AS<Result>) noexcept
{
  using intermediate = internal::result_type<
      T, U, Result, decltype (ktl::declval<T> () + ktl::declval<U> ())>;
  intermediate res = 0;
  if (__builtin_add_overflow (a, b, &res))
    {
      return (a < 0 || b < 0) ? ktl::numeric_limits<Result>::min ()
                              : ktl::numeric_limits<Result>::max ();
    }
  return clamp_cast<Result> (res);
}

// Returns the saturated result of addition on the given integer values, using
// the given integer result type.
template <typename Result, typename T, typename U>
[[nodiscard]] constexpr Result
saturate_add_as (T a, U b) noexcept
{
  return saturate_add (a, b, RESULT_AS<Result>);
}

// Returns the saturated result of subtraction on the given integer values. By
// default, the type of the result is deduced from the argument types using the
// normal integer promotion rules. The default can be overridden by passing
// RESULT_AS<type> as the final argument.
template <typename T, typename U,
          typename Result = decltype (ktl::declval<T> () - ktl::declval<U> ())>
[[nodiscard]] constexpr Result
saturate_subtract (T a, U b,
                   result_as_type<Result> = RESULT_AS<Result>) noexcept
{
  using intermediate = internal::result_type<
      T, U, Result, decltype (ktl::declval<T> () - ktl::declval<U> ())>;
  intermediate res = 0;
  if (__builtin_sub_overflow (a, b, &res))
    {
      return (a >= 0 && b < 0) ? ktl::numeric_limits<Result>::max ()
                               : ktl::numeric_limits<Result>::min ();
    }
  return clamp_cast<Result> (res);
}

// Returns the saturated result of subtraction on the given integer values,
// using the given integer result type.
template <typename Result, typename T, typename U>
[[nodiscard]] constexpr Result
saturate_subtract_as (T a, U b) noexcept
{
  return saturate_subtract (a, b, RESULT_AS<Result>);
}

// Returns the saturated result of multiplication on the given integer values.
// By default, the type of the result is deduced from the argument types using
// the normal integer promotion rules. The default can be overridden by passing
// RESULT_AS<type> as the final argument.
template <typename T, typename U,
          typename Result = decltype (ktl::declval<T> () * ktl::declval<U> ())>
[[nodiscard]] constexpr Result
saturate_multiply (T a, U b,
                   result_as_type<Result> = RESULT_AS<Result>) noexcept
{
  Result res = 0;
  if (__builtin_mul_overflow (a, b, &res))
    {
      return ((a < 0) ^ (b < 0)) ? ktl::numeric_limits<Result>::min ()
                                 : ktl::numeric_limits<Result>::max ();
    }
  return res;
}

// Returns the saturated result of multiplication on the given integer values,
// using the given integer result type.
template <typename Result, typename T, typename U>
[[nodiscard]] constexpr Result
saturate_multiply_as (T a, U b) noexcept
{
  return saturate_multiply (a, b, RESULT_AS<Result>);
}

} // namespace ffl

#endif // FFL_SATURATING_ARITHMETIC_H
