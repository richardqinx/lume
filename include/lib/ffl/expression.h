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
 * Adapted from Fuchsia Zircon's ffl/expression.h (BSD-style license).
 */
// Lazy fixed-point expression templates and format promotion rules for ffl.

#ifndef FFL_EXPRESSION_H
#define FFL_EXPRESSION_H

#include <lib/ffl/fixed_format.h>
#include <lib/ffl/saturating_arithmetic.h>
#include <lib/ffl/utility.h>
#include <ktl/algorithm.h>
#include <ktl/declval.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>

namespace ffl
{

// forward declaration.
template <typename Integer, size_t FractionalBits> class fixed;

// Enumeration representing the type or function of an expression.
enum class operation
{
  VALUE,
  ADDITION,
  SUBTRACTION,
  MULTIPLICATION,
  DIVISION,
  NEGATION,
  RESOLUTION,
};

// Traits type that determines the promoted result format, given an operation
// and input formats.
template <operation, typename, typename, typename = void>
struct promote_format;

template <typename SourceFormat, typename TargetFormat>
struct promote_format<operation::VALUE, SourceFormat, TargetFormat>
{
  static constexpr bool IS_SIGNED
      = ktl::is_signed_v<typename TargetFormat::integer>;
  static constexpr size_t FRACTIONAL_BITS = TargetFormat::FRACTIONAL_BITS;
  using integer
      = best_fitting<IS_SIGNED, ktl::max (SourceFormat::INTEGRAL_BITS,
                                          TargetFormat::INTEGRAL_BITS)
                                    + FRACTIONAL_BITS>;
  using format = fixed_format<integer, FRACTIONAL_BITS>;
};

template <typename LeftFormat, typename RightFormat>
struct promote_format<operation::ADDITION, LeftFormat, RightFormat>
{
  static constexpr bool IS_SIGNED = ktl::is_signed_v<
      decltype (ktl::declval<typename LeftFormat::integer> ()
                + ktl::declval<typename RightFormat::integer> ())>;
  static constexpr size_t FRACTIONAL_BITS
      = ktl::min (LeftFormat::FRACTIONAL_BITS, RightFormat::FRACTIONAL_BITS);
  using integer = best_fitting<IS_SIGNED, ktl::max (LeftFormat::POSITIVE_BITS,
                                                    RightFormat::POSITIVE_BITS)
                                              + 1>;
  using format = fixed_format<integer, FRACTIONAL_BITS>;
};

template <typename LeftFormat, typename RightFormat>
struct promote_format<operation::SUBTRACTION, LeftFormat, RightFormat>
{
  static constexpr bool IS_SIGNED = ktl::is_signed_v<
      decltype (ktl::declval<typename LeftFormat::integer> ()
                - ktl::declval<typename RightFormat::integer> ())>;
  static constexpr size_t FRACTIONAL_BITS
      = ktl::min (LeftFormat::FRACTIONAL_BITS, RightFormat::FRACTIONAL_BITS);
  using integer = best_fitting<IS_SIGNED, ktl::max (LeftFormat::POSITIVE_BITS,
                                                    RightFormat::POSITIVE_BITS)
                                              + 1>;
  using format = fixed_format<integer, FRACTIONAL_BITS>;
};

template <typename LeftFormat, typename RightFormat>
struct promote_format<operation::MULTIPLICATION, LeftFormat, RightFormat>
{
  static constexpr bool IS_SIGNED = ktl::is_signed_v<
      decltype (ktl::declval<typename LeftFormat::integer> ()
                * ktl::declval<typename RightFormat::integer> ())>;
  static constexpr size_t FRACTIONAL_BITS
      = LeftFormat::FRACTIONAL_BITS + RightFormat::FRACTIONAL_BITS;
  static constexpr size_t INTEGRAL_BITS = LeftFormat::INTEGRAL_BITS
                                          + RightFormat::INTEGRAL_BITS
                                          + (IS_SIGNED ? 1 : 0);
  using integer = best_fitting<IS_SIGNED, INTEGRAL_BITS + FRACTIONAL_BITS>;
  using format = fixed_format<integer, FRACTIONAL_BITS>;
};

template <typename LeftFormat, typename RightFormat, typename TargetFormat>
struct promote_format<operation::DIVISION, LeftFormat, RightFormat,
                      TargetFormat>
{
  static constexpr bool IS_SIGNED = ktl::is_signed_v<
      decltype (ktl::declval<typename LeftFormat::integer> ()
                / ktl::declval<typename RightFormat::integer> ())>;
  static constexpr size_t FRACTIONAL_BITS
      = TargetFormat::FRACTIONAL_BITS + RightFormat::FRACTIONAL_BITS;
  static constexpr size_t INTEGRAL_BITS = LeftFormat::INTEGRAL_BITS
                                          + RightFormat::FRACTIONAL_BITS
                                          + (IS_SIGNED ? 1 : 0);
  using integer = best_fitting<IS_SIGNED, INTEGRAL_BITS + FRACTIONAL_BITS>;
  using numerator_format = fixed_format<integer, FRACTIONAL_BITS>;
  using quotient_format = fixed_format<integer, TargetFormat::FRACTIONAL_BITS>;
};

// Type representing a node in an expression tree. Specializations implement
// the various types of expression nodes and their behavior. A specialization
// must have a template method to perform evaluation compatible with the
// following signature:
//
// template <typename TargetFormat>
// constexpr auto evaluate(TargetFormat) const { ... }
//
// The |TargetFormat| template parameter is an instantiation of fixed_format to
// provide a hint about the final format of the evaluated expression. This may
// be used to make resolution optimization decisions however, the result of the
// evaluate method is not required to be in TargetFormat.
//
// The return value of evaluate must be an instance of fixed_value<> and may be
// in any format suitable to the result of the expression node evaluation.
//
template <operation, typename... Args> struct expression;

// Specialization for immediate values in a particular format. This expression
// node takes a single template argument for the format of the value to store.
template <typename Integer, size_t FractionalBits>
struct expression<operation::VALUE, fixed_format<Integer, FractionalBits>>
{
  using format = fixed_format<Integer, FractionalBits>;

  // Constructs the expression node from a raw integer value already in the
  // fixed-point format specified by format.
  explicit constexpr expression (Integer raw_value) noexcept
      : value{ raw_value }
  {
  }
  // Constructs the expression node from a fixed instance of the same format.
  explicit constexpr expression (fixed<Integer, FractionalBits> f) noexcept
      : value{ f.raw_value () }
  {
  }

  const fixed_value<format> value;

  // Returns the underlying value. TargetFormat is ignored, conversion to the
  // final format is handled by the fixed constructor or assignment operator.
  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat) const noexcept
  {
    return value;
  }
};

// Specialization for negation of a subexpression. This expression node takes a
// single template argument for the subexpression to negate.
template <operation Op, typename... Args>
struct expression<operation::NEGATION, expression<Op, Args...>>
{
  template <typename T>
  constexpr expression (init_tag, T &&val) noexcept
      : value{ ktl::forward<T> (val) }
  {
  }

  const expression<Op, Args...> value;

  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat target_format) const noexcept
  {
    return perform (value.evaluate (target_format));
  }

private:
  template <typename TargetFormat>
  static constexpr auto
  perform (fixed_value<TargetFormat> val) noexcept
  {
    using integer = typename TargetFormat::integer;
    return fixed_value<TargetFormat>{ static_cast<integer> (-val.value) };
  }
};

// Specialization to coerce the precision of a subexpression. This expression
// node takes template arguments for the target precision and subexpression to
// coerce.
template <size_t FractionalBits, operation Op, typename... Args>
struct expression<operation::RESOLUTION, resolution_tag<FractionalBits>,
                  expression<Op, Args...>>
{
  template <typename T>
  constexpr expression (init_tag, T &&val) noexcept
      : value{ ktl::forward<T> (val) }
  {
  }

  const expression<Op, Args...> value;

  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat) const noexcept
  {
    using integer = best_fitting<TargetFormat::IS_SIGNED,
                                 TargetFormat::INTEGRAL_BITS + FractionalBits>;
    using intermediate_format = fixed_format<integer, FractionalBits>;
    return intermediate_format::convert (
        value.evaluate (intermediate_format{}));
  }
};

// Specialization for addition of subexpressions. This expression node takes
// two template arguments for the left-hand and right-hand subexpressions to
// add.
template <operation LeftOp, operation RightOp, typename... LeftArgs,
          typename... RightArgs>
struct expression<operation::ADDITION, expression<LeftOp, LeftArgs...>,
                  expression<RightOp, RightArgs...>>
{
  template <typename L, typename R>
  constexpr expression (L &&l, R &&r) noexcept
      : left{ ktl::forward<L> (l) }, right{ ktl::forward<R> (r) }
  {
  }

  const expression<LeftOp, LeftArgs...> left;
  const expression<RightOp, RightArgs...> right;

  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat target_format) const noexcept
  {
    return perform (left.evaluate (target_format),
                    right.evaluate (target_format));
  }

private:
  template <typename LeftFormat, typename RightFormat>
  static constexpr auto
  perform (fixed_value<LeftFormat> l, fixed_value<RightFormat> r) noexcept
  {
    using promote
        = promote_format<operation::ADDITION, LeftFormat, RightFormat>;
    using intermediate_format = typename promote::format;
    using integer = typename intermediate_format::integer;

    const auto lv = intermediate_format::convert (l);
    const auto rv = intermediate_format::convert (r);
    return fixed_value<intermediate_format>{ saturate_add_as<integer> (
        lv.value, rv.value) };
  }
};

// Specialization for subtraction of subexpressions. This expression node takes
// two template arguments for the left-hand and right-hand subexpressions to
// subtract.
template <operation LeftOp, operation RightOp, typename... LeftArgs,
          typename... RightArgs>
struct expression<operation::SUBTRACTION, expression<LeftOp, LeftArgs...>,
                  expression<RightOp, RightArgs...>>
{
  template <typename L, typename R>
  constexpr expression (L &&l, R &&r) noexcept
      : left{ ktl::forward<L> (l) }, right{ ktl::forward<R> (r) }
  {
  }

  const expression<LeftOp, LeftArgs...> left;
  const expression<RightOp, RightArgs...> right;

  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat target_format) const noexcept
  {
    return perform (left.evaluate (target_format),
                    right.evaluate (target_format));
  }

private:
  template <typename LeftFormat, typename RightFormat>
  static constexpr auto
  perform (fixed_value<LeftFormat> l, fixed_value<RightFormat> r) noexcept
  {
    using promote
        = promote_format<operation::SUBTRACTION, LeftFormat, RightFormat>;
    using intermediate_format = typename promote::format;
    using integer = typename intermediate_format::integer;

    const auto lv = intermediate_format::convert (l);
    const auto rv = intermediate_format::convert (r);
    return fixed_value<intermediate_format>{ saturate_subtract_as<integer> (
        lv.value, rv.value) };
  }
};

// Specialization for multiplication of subexpressions. This expression node
// takes two template arguments for the left-hand and right-hand subexpressions
// to multiply.
template <operation LeftOp, operation RightOp, typename... LeftArgs,
          typename... RightArgs>
struct expression<operation::MULTIPLICATION, expression<LeftOp, LeftArgs...>,
                  expression<RightOp, RightArgs...>>
{
  template <typename L, typename R>
  constexpr expression (L &&l, R &&r) noexcept
      : left{ ktl::forward<L> (l) }, right{ ktl::forward<R> (r) }
  {
  }

  const expression<LeftOp, LeftArgs...> left;
  const expression<RightOp, RightArgs...> right;

  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat target_format) const noexcept
  {
    return perform (left.evaluate (target_format),
                    right.evaluate (target_format));
  }

private:
  template <typename LeftFormat, typename RightFormat>
  static constexpr auto
  perform (fixed_value<LeftFormat> l, fixed_value<RightFormat> r) noexcept
  {
    using promote
        = promote_format<operation::MULTIPLICATION, LeftFormat, RightFormat>;
    using intermediate_format = typename promote::format;
    using integer = typename intermediate_format::integer;

    return fixed_value<intermediate_format>{ saturate_multiply_as<integer> (
        l.value, r.value) };
  }
};

// Specialization for division of subexpressions. This expression node takes
// two template arguments for the left-hand and right-hand subexpressions to
// divide.
template <operation LeftOp, operation RightOp, typename... LeftArgs,
          typename... RightArgs>
struct expression<operation::DIVISION, expression<LeftOp, LeftArgs...>,
                  expression<RightOp, RightArgs...>>
{
  template <typename L, typename R>
  constexpr expression (L &&l, R &&r) noexcept
      : left{ ktl::forward<L> (l) }, right{ ktl::forward<R> (r) }
  {
  }

  const expression<LeftOp, LeftArgs...> left;
  const expression<RightOp, RightArgs...> right;

  template <typename TargetFormat>
  [[nodiscard]] constexpr auto
  evaluate (TargetFormat target_format) const noexcept
  {
    return perform (target_format, left.evaluate (target_format),
                    right.evaluate (target_format));
  }

private:
  template <typename TargetFormat, typename LeftFormat, typename RightFormat>
  static constexpr auto
  perform (TargetFormat, fixed_value<LeftFormat> l,
           fixed_value<RightFormat> r) noexcept
  {
    using promote = promote_format<operation::DIVISION, LeftFormat,
                                   RightFormat, TargetFormat>;
    using numerator_format = typename promote::numerator_format;
    using quotient_format = typename promote::quotient_format;
    using integer = typename quotient_format::integer;

    const auto quotient = numerator_format::convert (l).value / r.value;
    return fixed_value<quotient_format>{ static_cast<integer> (quotient) };
  }
};

// Traits type to determine whether some type T may be converted to an
// expression and the specific type of expression it converts to.
template <typename T, typename Enabled = void>
struct expression_traits : ktl::false_type
{
};

template <typename Integer, size_t FractionalBits>
struct expression_traits<fixed<Integer, FractionalBits>> : ktl::true_type
{
  using expression_type
      = expression<operation::VALUE,
                   typename fixed<Integer, FractionalBits>::format>;
};

template <operation Op, typename... Args>
struct expression_traits<expression<Op, Args...>> : ktl::true_type
{
  using expression_type = expression<Op, Args...>;
};

template <typename T>
struct expression_traits<T, ktl::enable_if_t<ktl::is_integral_v<T>>>
    : ktl::true_type
{
  using expression_type = expression<operation::VALUE, fixed_format<T, 0>>;
};

// utility type to convert from T to its associated expression.
template <typename T>
using to_expression = typename expression_traits<T>::expression_type;

// Determine whether two operands can be compared; left() and right() convert
// them to a common format. Integer, fixed, and expression combinations are
// supported except integer/integer (handled by the language) and
// expression/expression (neither has a definite resolution). To compare two
// expressions, explicitly convert at least one to fixed first.
template <typename Left, typename Right, typename Enabled = void>
struct comparison_traits : ktl::false_type
{
};

// Specialization for comparison of two fixed values. Values are converted to a
// common format with suitable precision and the least resolution.
template <typename LeftInteger, size_t LeftFractionalBits,
          typename RightInteger, size_t RightFractionalBits>
struct comparison_traits<fixed<LeftInteger, LeftFractionalBits>,
                         fixed<RightInteger, RightFractionalBits>,
                         ktl::enable_if_t<ktl::is_signed_v<LeftInteger>
                                          == ktl::is_signed_v<RightInteger>>>
    : ktl::true_type
{
  // Extract the integral bits of each format.
  static constexpr size_t LEFT_INTEGRAL_BITS
      = fixed<LeftInteger, LeftFractionalBits>::format::INTEGRAL_BITS;
  static constexpr size_t RIGHT_INTEGRAL_BITS
      = fixed<RightInteger, RightFractionalBits>::format::INTEGRAL_BITS;
  // Use the least of the fractional bits of each format.
  static constexpr size_t TARGET_FRACTIONAL_BITS
      = ktl::min (LeftFractionalBits, RightFractionalBits);
  static constexpr size_t TARGET_INTEGRAL_BITS
      = ktl::max (LEFT_INTEGRAL_BITS, RIGHT_INTEGRAL_BITS);
  static constexpr bool IS_SIGNED
      = ktl::is_signed_v<LeftInteger> && ktl::is_signed_v<RightInteger>;

  // Use the best fitting integer that can accommodate the max range and min
  // resolution.
  using target_integer
      = best_fitting<IS_SIGNED, TARGET_INTEGRAL_BITS + TARGET_FRACTIONAL_BITS>;
  using target_type = fixed<target_integer, TARGET_FRACTIONAL_BITS>;

  static constexpr auto
  left (fixed<LeftInteger, LeftFractionalBits> val) noexcept
  {
    return target_type{ target_type::format::convert (val.value ()) };
  }

  static constexpr auto
  right (fixed<RightInteger, RightFractionalBits> val) noexcept
  {
    return target_type{ target_type::format::convert (val.value ()) };
  }
};

// Specialization for comparing fixed with expression. The expression is
// evaluated and converted to the same format as fixed before comparison.
template <typename Integer, size_t FractionalBits, operation Op,
          typename... Args>
struct comparison_traits<fixed<Integer, FractionalBits>,
                         expression<Op, Args...>> : ktl::true_type
{
  static constexpr auto
  left (fixed<Integer, FractionalBits> val) noexcept
  {
    return val;
  }

  static constexpr auto
  right (expression<Op, Args...> expr) noexcept
  {
    return fixed<Integer, FractionalBits>{ expr };
  }
};

// Specialization for comparing expression with fixed. The expression is
// evaluated and converted to the same format as fixed before comparison.
template <typename Integer, size_t FractionalBits, operation Op,
          typename... Args>
struct comparison_traits<expression<Op, Args...>,
                         fixed<Integer, FractionalBits>> : ktl::true_type
{
  static constexpr auto
  left (expression<Op, Args...> expr) noexcept
  {
    return fixed<Integer, FractionalBits>{ expr };
  }

  static constexpr auto
  right (fixed<Integer, FractionalBits> val) noexcept
  {
    return val;
  }
};

// Specialization for comparing fixed with integer. Both values are converted
// to a common format with suitable precision and the same resolution as the
// fixed argument.
template <typename Integer, size_t FractionalBits, typename T>
struct comparison_traits<
    fixed<Integer, FractionalBits>, T,
    ktl::enable_if_t<ktl::is_integral_v<T>
                     && ktl::is_signed_v<Integer> == ktl::is_signed_v<T>>>
    : ktl::true_type
{
  using target_integer
      = best_fitting<ktl::is_signed_v<Integer>,
                     ktl::max (INTEGER_PRECISION<Integer>,
                               INTEGER_PRECISION<T> + FractionalBits)>;
  using target_type = fixed<target_integer, FractionalBits>;

  static constexpr auto
  left (fixed<Integer, FractionalBits> val) noexcept
  {
    return target_type{ target_type::format::convert (val.value ()) };
  }

  static constexpr auto
  right (T val) noexcept
  {
    return target_type{ to_expression<T> (val) };
  }
};

// Specialization for comparing integer with fixed. Both values are converted
// to a common format with suitable precision and the same resolution as the
// fixed argument.
template <typename Integer, size_t FractionalBits, typename T>
struct comparison_traits<
    T, fixed<Integer, FractionalBits>,
    ktl::enable_if_t<ktl::is_integral_v<T>
                     && ktl::is_signed_v<Integer> == ktl::is_signed_v<T>>>
    : ktl::true_type
{
  using target_integer
      = best_fitting<ktl::is_signed_v<Integer>,
                     ktl::max (INTEGER_PRECISION<Integer>,
                               INTEGER_PRECISION<T> + FractionalBits)>;
  using target_type = fixed<target_integer, FractionalBits>;

  static constexpr auto
  left (T val) noexcept
  {
    return target_type{ to_expression<T> (val) };
  }

  static constexpr auto
  right (fixed<Integer, FractionalBits> val) noexcept
  {
    return target_type{ target_type::format::convert (val.value ()) };
  }
};

template <typename Left, typename Right, typename Return = void>
using enable_if_comparison_expression
    = ktl::enable_if_t<comparison_traits<Left, Right>::value, Return>;

// Alias for a value expression node type.
template <typename Integer, size_t FractionalBits>
using value_expression
    = expression<operation::VALUE, fixed_format<Integer, FractionalBits>>;

// Alias for a negation expression node type.
template <typename T>
using negation_expression = expression<operation::NEGATION, to_expression<T>>;

// Alias for a precision expression node type.
template <size_t FractionalBits, typename T>
using resolution_expression
    = expression<operation::RESOLUTION, resolution_tag<FractionalBits>,
                 to_expression<T>>;

// Alias for an addition expression node type.
template <typename Left, typename Right>
using addition_expression
    = expression<operation::ADDITION, to_expression<Left>,
                 to_expression<Right>>;

// Alias for a subtraction expression node type.
template <typename Left, typename Right>
using subtraction_expression
    = expression<operation::SUBTRACTION, to_expression<Left>,
                 to_expression<Right>>;

// Alias for a multiplication expression node type.
template <typename Left, typename Right>
using multiplication_expression
    = expression<operation::MULTIPLICATION, to_expression<Left>,
                 to_expression<Right>>;

// Alias for a division expression node type.
template <typename Left, typename Right>
using division_expression
    = expression<operation::DIVISION, to_expression<Left>,
                 to_expression<Right>>;

// Enable if T can be converted into a unary expression node.
template <typename T, typename Return = void>
using enable_if_unary_expression
    = ktl::enable_if_t<expression_traits<T>::value, Return>;

// Enable if T and U can be converted into a binary expression node.
template <typename T, typename U, typename Return = void>
using enable_if_binary_expression = ktl::enable_if_t<
    expression_traits<T>::value && expression_traits<U>::value
        && !(ktl::is_integral_v<T> && ktl::is_integral_v<U>),
    Return>;

} // namespace ffl

#endif // FFL_EXPRESSION_H
