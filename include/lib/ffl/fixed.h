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
 * Adapted from Fuchsia Zircon's ffl/fixed.h (BSD-style license).
 */
// Header-only multi-precision fixed-point math library with convergent rounding.

#ifndef FFL_FIXED_H
#define FFL_FIXED_H

#include <lib/ffl/expression.h>
#include <lib/ffl/fixed_format.h>
#include <lib/ffl/saturating_arithmetic.h>
#include <lib/ffl/utility.h>
#include <ktl/type_traits.h>
#include <stddef.h>

namespace ffl
{

// Fixed-point value backed by `Integer` with `FractionalBits` fractional bits.
// Arithmetic expressions build lazy expression trees evaluated with optimal
// intermediate precision when assigned to a destination `fixed<...>`.
//
// Example:
//   ffl::fixed<int64_t, 10> ratio = ffl::from_ratio (1, 3);
//   int64_t scaled = (ratio * 300).round ();
template <typename Integer, size_t FractionalBits> class fixed
{
public:
  using format = fixed_format<Integer, FractionalBits>;

  [[nodiscard]] static constexpr fixed
  from_raw (Integer value) noexcept
  {
    return value_expression<Integer, FractionalBits>{ value };
  }

  [[nodiscard]] static constexpr fixed
  min () noexcept
  {
    return from_raw (format::MIN);
  }

  [[nodiscard]] static constexpr fixed
  max () noexcept
  {
    return from_raw (format::MAX);
  }

  [[nodiscard]] static constexpr fixed
  epsilon () noexcept
  {
    return from_raw (1);
  }

  constexpr fixed () noexcept = default;
  constexpr fixed (const fixed &) noexcept = default;
  constexpr fixed &operator= (const fixed &) noexcept = default;

  explicit constexpr fixed (Integer value) noexcept
      : fixed{ to_expression<Integer>{ value } }
  {
  }

  template <operation Op, typename... Args>
  constexpr fixed (expression<Op, Args...> expr) noexcept
      : fixed{ format::convert (expr.evaluate (format{})) }
  {
  }

  template <typename OtherInteger, size_t OtherFractionalBits,
            typename
            = ktl::enable_if_t<!ktl::is_same_v<Integer, OtherInteger>
                               || FractionalBits != OtherFractionalBits>>
  explicit constexpr fixed (
      const fixed<OtherInteger, OtherFractionalBits> &other) noexcept
      : fixed{ format::convert (other.value ()) }
  {
  }

  template <operation Op, typename... Args>
  constexpr fixed &
  operator= (expression<Op, Args...> expr) noexcept
  {
    return *this = fixed{ expr };
  }

  constexpr fixed (fixed_value<format> val) noexcept
      : m_value{ format::saturate (val) }
  {
  }

  constexpr fixed &
  operator= (fixed_value<format> val) noexcept
  {
    return *this = fixed{ val };
  }

  [[nodiscard]] constexpr Integer
  raw_value () const noexcept
  {
    return m_value;
  }

  [[nodiscard]] constexpr fixed_value<format>
  value () const noexcept
  {
    return fixed_value<format>{ m_value };
  }

  [[nodiscard]] constexpr Integer
  ceiling () const noexcept
  {
    const Integer val = m_value / format::ADJUSTMENT_FACTOR;
    const Integer power = static_cast<Integer> (format::ADJUSTED_POWER);
    const auto saturated = (format::IS_UNSIGNED || val >= 0)
                               ? saturate_add_as<Integer> (
                                     val, format::ADJUSTED_FRACTIONAL_MASK)
                               : val;
    return static_cast<Integer> (saturated / power);
  }

  [[nodiscard]] constexpr Integer
  floor () const noexcept
  {
    const Integer val = m_value / format::ADJUSTMENT_FACTOR;
    const Integer power = static_cast<Integer> (format::ADJUSTED_POWER);
    const Integer masked
        = static_cast<Integer> (val & format::ADJUSTED_INTEGRAL_MASK);
    return static_cast<Integer> (masked / power);
  }

  [[nodiscard]] constexpr Integer
  round () const noexcept
  {
    const Integer val = m_value / format::ADJUSTMENT_FACTOR;
    const Integer power = static_cast<Integer> (format::ADJUSTED_POWER);
    const Integer rounded
        = format::round (val, TO_PLACE<format::ADJUSTED_FRACTIONAL_BITS>);
    return format::saturate (static_cast<Integer> (rounded / power));
  }

  [[nodiscard]] constexpr fixed
  integral () const noexcept
  {
    if constexpr (format::INTEGRAL_BITS == 0)
      {
        if constexpr (format::IS_SIGNED)
          {
            if (*this <= fixed{ -1 })
              {
                return fixed{ -1 };
              }
          }
        return fixed{ 0 };
      }
    else
      {
        return fixed (m_value / static_cast<Integer> (format::POWER));
      }
  }

  [[nodiscard]] constexpr fixed
  fraction () const noexcept
  {
    return *this - integral ();
  }

  [[nodiscard]] constexpr fixed
  absolute () const noexcept
  {
    const Integer mask = static_cast<Integer> (-(m_value < 0));
    const Integer one = static_cast<Integer> (mask & 1);
    Integer abs_val = 0;
    if (__builtin_add_overflow (static_cast<Integer> (m_value ^ mask), one,
                                &abs_val))
      {
        abs_val = format::MAX;
      }
    return from_raw (abs_val);
  }

  [[nodiscard]] constexpr bool
  operator< (fixed other) const noexcept
  {
    return m_value < other.m_value;
  }
  [[nodiscard]] constexpr bool
  operator> (fixed other) const noexcept
  {
    return m_value > other.m_value;
  }
  [[nodiscard]] constexpr bool
  operator<= (fixed other) const noexcept
  {
    return m_value <= other.m_value;
  }
  [[nodiscard]] constexpr bool
  operator>= (fixed other) const noexcept
  {
    return m_value >= other.m_value;
  }
  [[nodiscard]] constexpr bool
  operator== (fixed other) const noexcept
  {
    return m_value == other.m_value;
  }
  [[nodiscard]] constexpr bool
  operator!= (fixed other) const noexcept
  {
    return m_value != other.m_value;
  }

  template <typename T, typename = enable_if_unary_expression<T>>
  constexpr fixed &
  operator+= (T expr) noexcept
  {
    *this = *this + expr;
    return *this;
  }
  template <typename T, typename = enable_if_unary_expression<T>>
  constexpr fixed &
  operator-= (T expr) noexcept
  {
    *this = *this - expr;
    return *this;
  }
  template <typename T, typename = enable_if_unary_expression<T>>
  constexpr fixed &
  operator*= (T expr) noexcept
  {
    *this = *this * expr;
    return *this;
  }
  template <typename T, typename = enable_if_unary_expression<T>>
  constexpr fixed &
  operator/= (T expr) noexcept
  {
    *this = *this / expr;
    return *this;
  }

private:
  Integer m_value;
};

template <typename Integer, typename T,
          typename = enable_if_unary_expression<T>>
[[nodiscard]] inline constexpr auto
round (T expr) noexcept
{
  const fixed<Integer, 0> val{ to_expression<T>{ expr } };
  return val.round ();
}

template <typename Integer,
          typename = ktl::enable_if_t<ktl::is_integral_v<Integer>>>
[[nodiscard]] inline constexpr auto
from_integer (Integer value) noexcept
{
  return to_expression<Integer>{ value };
}

template <typename Integer,
          typename = ktl::enable_if_t<ktl::is_integral_v<Integer>>>
[[nodiscard]] inline constexpr auto
from_ratio (Integer numerator, Integer denominator) noexcept
{
  return division_expression<Integer, Integer>{ numerator, denominator };
}

template <size_t FractionalBits, typename T>
[[nodiscard]] inline constexpr auto
to_resolution (T expr) noexcept
{
  return resolution_expression<FractionalBits, T>{ init_tag{}, expr };
}

template <size_t FractionalBits, typename Integer>
[[nodiscard]] inline constexpr auto
from_raw (Integer value) noexcept
{
  return value_expression<Integer, FractionalBits>{ value };
}

template <typename Left, typename Right,
          typename = enable_if_comparison_expression<Left, Right>>
[[nodiscard]] inline constexpr bool
operator< (Left left, Right right) noexcept
{
  using traits = comparison_traits<Left, Right>;
  return traits::left (left) < traits::right (right);
}

template <typename Left, typename Right,
          typename = enable_if_comparison_expression<Left, Right>>
[[nodiscard]] inline constexpr bool
operator> (Left left, Right right) noexcept
{
  using traits = comparison_traits<Left, Right>;
  return traits::left (left) > traits::right (right);
}

template <typename Left, typename Right,
          typename = enable_if_comparison_expression<Left, Right>>
[[nodiscard]] inline constexpr bool
operator<= (Left left, Right right) noexcept
{
  using traits = comparison_traits<Left, Right>;
  return traits::left (left) <= traits::right (right);
}

template <typename Left, typename Right,
          typename = enable_if_comparison_expression<Left, Right>>
[[nodiscard]] inline constexpr bool
operator>= (Left left, Right right) noexcept
{
  using traits = comparison_traits<Left, Right>;
  return traits::left (left) >= traits::right (right);
}

template <typename Left, typename Right,
          typename = enable_if_comparison_expression<Left, Right>>
[[nodiscard]] inline constexpr bool
operator== (Left left, Right right) noexcept
{
  using traits = comparison_traits<Left, Right>;
  return traits::left (left) == traits::right (right);
}

template <typename Left, typename Right,
          typename = enable_if_comparison_expression<Left, Right>>
[[nodiscard]] inline constexpr bool
operator!= (Left left, Right right) noexcept
{
  using traits = comparison_traits<Left, Right>;
  return traits::left (left) != traits::right (right);
}

template <typename Left, typename Right,
          typename = enable_if_binary_expression<Left, Right>>
[[nodiscard]] inline constexpr auto
operator+ (Left left, Right right) noexcept
{
  return addition_expression<Left, Right>{ left, right };
}

template <typename T, typename = enable_if_unary_expression<T>>
[[nodiscard]] inline constexpr auto
operator- (T value) noexcept
{
  return negation_expression<T>{ init_tag{}, value };
}

template <typename Left, typename Right,
          typename = enable_if_binary_expression<Left, Right>>
[[nodiscard]] inline constexpr auto
operator- (Left left, Right right) noexcept
{
  return subtraction_expression<Left, Right>{ left, right };
}

template <typename Left, typename Right,
          typename = enable_if_binary_expression<Left, Right>>
[[nodiscard]] inline constexpr auto
operator* (Left left, Right right) noexcept
{
  return multiplication_expression<Left, Right>{ left, right };
}

template <typename Left, typename Right,
          typename = enable_if_binary_expression<Left, Right>>
[[nodiscard]] inline constexpr auto
operator/ (Left left, Right right) noexcept
{
  return division_expression<Left, Right>{ left, right };
}

} // namespace ffl

#endif // FFL_FIXED_H
