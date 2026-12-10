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
// Header-only multi-precision fixed-point math library with convergent
// rounding.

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

// Represents a fixed-point value using the given integer base type |Integer|
// and the given number of fractional bits |FractionalBits|. this type supports
// standard arithmetic operations and comparisons between the same type, fixed-
// point types with different precision/resolution, and integer values.
//
// Arithmetic operations are not immediately computed. Instead, arithmetic
// expressions involving fixed-point types are assembled into intermediate
// expression trees (via the expression template type) that capture operands
// and order of operations. The value of the expression tree is evaluated when
// it is assigned to a fixed-point variable. using this approach the precision
// and resolution of intermediate values are selected at compile time, based on
// the final precision and resolution of the destination variable.
//
// See the upstream ffl README for a more detailed discussion of fixed-point
// arithmetic, rounding, precision, and resolution in this library.
//
// Example:
//   ffl::fixed<int64_t, 10> ratio = ffl::from_ratio (1, 3);
//   ffl::fixed<int64_t, 10> scaled = ratio * 300;
//   int64_t rounded = scaled.round ();
//
template <typename Integer, size_t FractionalBits> class fixed
{
public:
  // Alias of the fixed_format type describing traits and low-level operations
  // on the fixed-point representation of this type.
  using format = fixed_format<Integer, FractionalBits>;

  // Interpret an already scaled integer in this fixed-point format.
  [[nodiscard]] static constexpr fixed
  from_raw (Integer value) noexcept
  {
    return value_expression<Integer, FractionalBits>{ value };
  }

  // Lowest representable fixed-point value.
  [[nodiscard]] static constexpr fixed
  min () noexcept
  {
    return from_raw (format::MIN);
  }

  // Highest representable fixed-point value.
  [[nodiscard]] static constexpr fixed
  max () noexcept
  {
    return from_raw (format::MAX);
  }

  // Smallest positive representable fixed-point value: one raw unit.
  [[nodiscard]] static constexpr fixed
  epsilon () noexcept
  {
    return from_raw (1);
  }

  // fixed is default constructible without a default value, which is the same
  // as for plain integer types. this is permitted in constexpr contexts as
  // long as the underling integer member |m_value| is initialized before use.
  constexpr fixed () noexcept = default;
  // fixed is copy constructible and assignable.
  constexpr fixed (const fixed &) noexcept = default;
  constexpr fixed &operator= (const fixed &) noexcept = default;

  // explicit conversion from an integer value. The value is saturated to fit
  // within the integer precision defined by format::INTEGRAL_BITS.
  explicit constexpr fixed (Integer value) noexcept
      : fixed{ to_expression<Integer>{ value } }
  {
  }

  // Implicit conversion from an intermediate expression. The value is
  // converted to the precision and resolution of this type, if necessary.
  template <operation Op, typename... Args>
  constexpr fixed (expression<Op, Args...> expr) noexcept
      : fixed{ format::convert (expr.evaluate (format{})) }
  {
  }

  // explicit conversion from another fixed point type. The value is converted
  // to the precision and resolution of this type, if necessary.
  template <typename OtherInteger, size_t OtherFractionalBits,
            typename
            = ktl::enable_if_t<!ktl::is_same_v<Integer, OtherInteger>
                               || FractionalBits != OtherFractionalBits>>
  explicit constexpr fixed (
      const fixed<OtherInteger, OtherFractionalBits> &other) noexcept
      : fixed{ format::convert (other.value ()) }
  {
  }

  // Assignment from an intermediate expression. The value is rounded and
  // saturated to fit within the precision and resolution of this type, if
  // necessary.
  template <operation Op, typename... Args>
  constexpr fixed &
  operator= (expression<Op, Args...> expr) noexcept
  {
    return *this = fixed{ expr };
  }

  // Implicit conversion from an intermediate value of the same format.
  constexpr fixed (fixed_value<format> val) noexcept
      : m_value{ format::saturate (val) }
  {
  }

  // Assignment from an intermediate value of the same format.
  constexpr fixed &
  operator= (fixed_value<format> val) noexcept
  {
    return *this = fixed{ val };
  }

  // Return the underlying integer, including its fractional-bit scaling.
  [[nodiscard]] constexpr Integer
  raw_value () const noexcept
  {
    return m_value;
  }

  // Return an intermediate value retaining this format.
  [[nodiscard]] constexpr fixed_value<format>
  value () const noexcept
  {
    return fixed_value<format>{ m_value };
  }

  // Closest integer greater than or equal to this value.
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

  // Closest integer less than or equal to this value.
  [[nodiscard]] constexpr Integer
  floor () const noexcept
  {
    const Integer val = m_value / format::ADJUSTMENT_FACTOR;
    const Integer power = static_cast<Integer> (format::ADJUSTED_POWER);
    const Integer masked
        = static_cast<Integer> (val & format::ADJUSTED_INTEGRAL_MASK);
    return static_cast<Integer> (masked / power);
  }

  // Nearest integer, resolving halfway cases with round-half-to-even.
  [[nodiscard]] constexpr Integer
  round () const noexcept
  {
    const Integer val = m_value / format::ADJUSTMENT_FACTOR;
    const Integer power = static_cast<Integer> (format::ADJUSTED_POWER);
    const Integer rounded
        = format::round (val, TO_PLACE<format::ADJUSTED_FRACTIONAL_BITS>);
    return format::saturate (static_cast<Integer> (rounded / power));
  }

  // Integral component, retaining the sign: a value of -2.5 yields -2. For any
  // initialized fixed f, f.integral () + f.fraction () == f.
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

  // Fractional component, retaining the sign: -2.5 yields -0.5. See integral()
  // for the decomposition invariant.
  [[nodiscard]] constexpr fixed
  fraction () const noexcept
  {
    return *this - integral ();
  }

  // Absolute value, clamped to max() if the positive value is out of range.
  [[nodiscard]] constexpr fixed
  absolute () const noexcept
  {
    // Compute a mask and bit to conditionally convert |m_value| to positive.
    // When |m_value| is negative, then |mask| = -1 and |one| = 1, otherwise
    // both are zero.
    const Integer mask = static_cast<Integer> (-(m_value < 0));
    const Integer one = static_cast<Integer> (mask & 1);
    // Compute a clamped two's complement. For nonnegative m_value the mask
    // and increment are zero; the most negative value clamps to format::MAX.
    Integer abs_val = 0;
    if (__builtin_add_overflow (static_cast<Integer> (m_value ^ mask), one,
                                &abs_val))
      {
        abs_val = format::MAX;
      }
    return from_raw (abs_val);
  }

  // Relational operators for values having the same format.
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

  // Compound assignment operators.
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

// utility to round an expression to the given Integer.
template <typename Integer, typename T,
          typename = enable_if_unary_expression<T>>
[[nodiscard]] inline constexpr auto
round (T expr) noexcept
{
  const fixed<Integer, 0> val{ to_expression<T>{ expr } };
  return val.round ();
}

// utility to create an expression node from an integer value.
template <typename Integer,
          typename = ktl::enable_if_t<ktl::is_integral_v<Integer>>>
[[nodiscard]] inline constexpr auto
from_integer (Integer value) noexcept
{
  return to_expression<Integer>{ value };
}

// utility to create an expression node from an integer ratio. May be used to
// initialize a fixed variable from a ratio.
template <typename Integer,
          typename = ktl::enable_if_t<ktl::is_integral_v<Integer>>>
[[nodiscard]] inline constexpr auto
from_ratio (Integer numerator, Integer denominator) noexcept
{
  return division_expression<Integer, Integer>{ numerator, denominator };
}

// utility to coerce an expression to the given resolution.
template <size_t FractionalBits, typename T>
[[nodiscard]] inline constexpr auto
to_resolution (T expr) noexcept
{
  return resolution_expression<FractionalBits, T>{ init_tag{}, expr };
}

// utility to create a value expression from a raw integer value already in the
// fixed-point format with the given number of fractional bits.
template <size_t FractionalBits, typename Integer>
[[nodiscard]] inline constexpr auto
from_raw (Integer value) noexcept
{
  return value_expression<Integer, FractionalBits>{ value };
}

// Relational operators.
//
// fixed-to-fixed comparisons convert to an intermediate type with suitable
// precision and the least resolution of the two operands, using convergent
// rounding to reduce resolution and avoid bias.
//
// fixed-to-integer comparisons convert to an intermediate type with suitable
// precision and the resolution of the fixed-point type. this is less
// surprising when comparing a fixed-point type to zero and other integer
// constants.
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

// Arithmetic accepts fixed values, integers, and expressions in combination.
// Integer/integer operations remain built-in operations. The result captures
// operands and operations for evaluation when assigned to a fixed value;
// expressions can be assembled in stages and evaluated in different formats.
//
//   const int32_t value = 10;
//   const int32_t offset = 2;
//   const auto quotient = from_ratio (value, 3);
//   const fixed<int32_t, 1> low_precision = quotient;
//   const fixed<int64_t, 10> high_precision = quotient;
//   const auto with_offset = quotient + to_resolution<10> (offset);
//   const fixed<int64_t, 10> high_precision_with_offset = with_offset;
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
