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
 * Adapted from Fuchsia Zircon's ffl/fixed_format.h (BSD-style license).
 */
// Fixed-point format traits, convergent rounding, and resolution conversion.

#ifndef FFL_FIXED_FORMAT_H
#define FFL_FIXED_FORMAT_H

#include <lib/ffl/saturating_arithmetic.h>
#include <lib/ffl/utility.h>
#include <ktl/algorithm.h>
#include <ktl/limits.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ffl
{

// Forward declaration.
template <typename Integer, size_t FractionalBits> struct fixed_format;

// Type representing an intermediate value of a given fixed_format.
template <typename> struct fixed_value;

template <typename Integer, size_t FractionalBits>
struct fixed_value<fixed_format<Integer, FractionalBits>>
{
  using format = fixed_format<Integer, FractionalBits>;

  explicit constexpr fixed_value (Integer val) noexcept : value{ val } {}
  const Integer value;
};

// Predicate to determine whether the given integer type and number of
// fractional bits is valid.
template <typename Integer, size_t FractionalBits>
inline constexpr bool FORMAT_IS_VALID
    = (ktl::is_signed_v<Integer> && FractionalBits < sizeof (Integer) * 8)
      || (ktl::is_unsigned_v<Integer>
          && FractionalBits <= sizeof (Integer) * 8);

// Type representing the format of a fixed-point value in terms of the
// underlying integer type and fractional precision. Provides key constants and
// operations for fixed-point computation and format manipulation.
template <typename IntegerT, size_t FractionalBitsV> struct fixed_format
{
  static_assert (ktl::is_integral_v<IntegerT>,
                 "IntegerT must be an integral type");
  static_assert (FORMAT_IS_VALID<IntegerT, FractionalBitsV>,
                 "FractionalBits must fit within positive bits");
  static_assert (sizeof (IntegerT) * 8 <= 64,
                 "IntegerT must have at most 64 bits");

  // Underlying integral representation and its corresponding unsigned type.
  using integer = IntegerT;
  using unsigned_integer = ktl::make_unsigned_t<integer>;

  // Indicates whether the underlying integer is signed or unsigned.
  static constexpr bool IS_SIGNED = ktl::is_signed_v<integer>;
  static constexpr bool IS_UNSIGNED = ktl::is_unsigned_v<integer>;

  // Numeric constants for fixed-point computations.
  static constexpr size_t BITS = sizeof (integer) * 8;
  static constexpr size_t FRACTIONAL_BITS = FractionalBitsV;
  static constexpr size_t INTEGRAL_BITS
      = BITS - FRACTIONAL_BITS - (IS_SIGNED ? 1 : 0);
  static constexpr size_t POSITIVE_BITS = INTEGRAL_BITS + FRACTIONAL_BITS;
  static constexpr size_t POWER
      = FRACTIONAL_BITS == 64 ? 0 : size_t{ 1 } << FRACTIONAL_BITS;

  static constexpr integer FRACTIONAL_MASK = static_cast<integer> (POWER - 1);
  static constexpr integer INTEGRAL_MASK
      = static_cast<integer> (~FRACTIONAL_MASK);
  static constexpr integer SIGN_BIT
      = IS_SIGNED ? static_cast<integer> (unsigned_integer{ 1 } << (BITS - 1))
                  : integer{ 0 };
  static constexpr integer BINARY_POINT
      = FRACTIONAL_BITS > 0 ? static_cast<integer> (unsigned_integer{ 1 }
                                                    << (FRACTIONAL_BITS - 1))
                            : integer{ 0 };
  static constexpr integer ONES_PLACE
      = FRACTIONAL_BITS == BITS
            ? integer{ 0 }
            : static_cast<integer> (unsigned_integer{ 1 } << FRACTIONAL_BITS);

  // Indicates whether positive one can only be represented fractionally. That
  // is, the format has zero positive integral bits.
  static constexpr bool APPROXIMATE_UNIT
      = (IS_SIGNED && FRACTIONAL_BITS == BITS - 1) || FRACTIONAL_BITS == BITS;

  // Adjusted numeric constants for conversions that need headroom when there
  // are zero positive integral bits.
  static constexpr size_t ADJUSTED_FRACTIONAL_BITS
      = FRACTIONAL_BITS - (APPROXIMATE_UNIT ? 1 : 0);
  static constexpr size_t ADJUSTED_POWER = size_t{ 1 }
                                           << ADJUSTED_FRACTIONAL_BITS;
  static constexpr integer ADJUSTMENT_FACTOR = APPROXIMATE_UNIT ? 2 : 1;
  static constexpr integer ADJUSTED_FRACTIONAL_MASK
      = static_cast<integer> (ADJUSTED_POWER - 1);
  static constexpr integer ADJUSTED_INTEGRAL_MASK
      = static_cast<integer> (~ADJUSTED_FRACTIONAL_MASK);

  static constexpr integer MIN = ktl::numeric_limits<integer>::min ();
  static constexpr integer MAX = ktl::numeric_limits<integer>::max ();
  static constexpr integer INTEGRAL_MIN
      = FRACTIONAL_BITS == 64 ? 0 : static_cast<integer> (MIN / POWER);
  static constexpr integer INTEGRAL_MAX
      = FRACTIONAL_BITS == 64 ? 0 : static_cast<integer> (MAX / POWER);

  // Saturates an intermediate value to the valid range of the base type.
  template <typename I, typename = ktl::enable_if_t<ktl::is_integral_v<I>>>
  [[nodiscard]] static constexpr integer
  saturate (I value) noexcept
  {
    return clamp_cast<integer> (value);
  }

  [[nodiscard]] static constexpr integer
  saturate (fixed_value<fixed_format> value) noexcept
  {
    return saturate (value.value);
  }

  // Rounds |value| to the given significant bit |Place| using the convergent,
  // or round-half-to-even, method to eliminate positive/negative and
  // towards/away from zero biases. This is the default rounding mode used in
  // IEEE 754 computing functions and operators.
  //
  // References:
  //   https://en.wikipedia.org/wiki/Rounding#Round_half_to_even
  //   https://en.wikipedia.org/wiki/Nearest_integer_function
  //
  // For example, rounding an 8bit value to bit 4 produces these values in the
  // constants defined below:
  //
  // uint8_t value = vvvphmmm
  //
  // place_bit      = 00010000 -> 000p0000
  // place_mask     = 11110000 -> vvvp0000
  // half_bit       = 00001000 -> 0000h000
  // below_half_mask = 00000111 -> 00000mmm
  //
  // Rounding half to even is computed as follows:
  //
  //    place_bit        00010000
  //    below_half_mask   00000111
  // |  ------------------------
  //                    00010111
  //    value           vvvvvvvv
  // & ------------------------
  //                    000v0vvv
  //                    non-zero
  // ? ------------------------
  //    half_bit         00001000
  // : zero 00000000
  //    ------------------------
  //    round_bit       0000r000
  //    value           vvvvvvvv
  // +  ------------------------
  //    rounded         rrrrxxxx
  //    place_mask       11110000
  // & ------------------------
  //    result          rrrr0000
  //
  template <size_t Place, typename = ktl::enable_if_t<(Place < POSITIVE_BITS)>>
  [[nodiscard]] static constexpr integer
  round (integer value, bit_pos<Place>) noexcept
  {
    // Bit of the significant figure to round to and mask of the significant
    // bits after rounding.
    const integer place_bit
        = static_cast<integer> (unsigned_integer{ 1 } << Place);
    const integer place_mask = static_cast<integer> (~(place_bit - 1));
    // Bit representing one half of the significant figure to round to and mask
    // of the bits below it, if any.
    const integer half_bit
        = static_cast<integer> (unsigned_integer{ 1 } << (Place - 1));
    const integer below_half_mask = static_cast<integer> (
        static_cast<unsigned_integer> (~place_mask) >> 1);

    // round half to even.
    const integer round_bit = (value & (place_bit | below_half_mask)) != 0
                                  ? half_bit
                                  : integer{ 0 };
    const integer rounded = saturate_add_as<integer> (value, round_bit);
    return static_cast<integer> (rounded & place_mask);
  }

  // Rounding to the zeroth bit is a no-op.
  [[nodiscard]] static constexpr integer
  round (integer value, bit_pos<0>) noexcept
  {
    return value;
  }

  // Round around the integer position in this format.
  [[nodiscard]] static constexpr integer
  round (integer value) noexcept
  {
    return round (value, TO_PLACE<FRACTIONAL_BITS>);
  }

  // Converts an intermediate value in SourceFormat to this format, rounding as
  // necessary.
  template <typename SourceFormat>
  [[nodiscard]] static constexpr fixed_value<fixed_format>
  convert (fixed_value<SourceFormat> value) noexcept
  {
    using intermediate
        = best_fitting<IS_SIGNED,
                       ktl::max (SourceFormat::INTEGRAL_BITS, INTEGRAL_BITS)
                           + ktl::max (SourceFormat::FRACTIONAL_BITS,
                                       FRACTIONAL_BITS)>;
    using intermediate_format
        = fixed_format<intermediate, SourceFormat::FRACTIONAL_BITS>;

    // convert to the common precision. This will only clamp when converting
    // from a negative signed value to unsigned or when converting a large
    // unsigned 64bit value to signed. All other cases optimize out.
    const intermediate promoted_value = clamp_cast<intermediate> (value.value);

    // Increase or decrease the source resolution to match this format.
    if constexpr (SourceFormat::FRACTIONAL_BITS > FRACTIONAL_BITS)
      {
        const intermediate shifted_value
            = promoted_value / intermediate_format::ADJUSTMENT_FACTOR;
        constexpr size_t delta
            = intermediate_format::ADJUSTED_FRACTIONAL_BITS - FRACTIONAL_BITS;
        const auto power = static_cast<intermediate> (
            ktl::make_unsigned_t<intermediate>{ 1 } << delta);
        const auto converted_value
            = intermediate_format::round (shifted_value, TO_PLACE<delta>)
              / power;
        return fixed_value<fixed_format>{ clamp_cast<integer> (
            converted_value) };
      }
    else if constexpr (SourceFormat::FRACTIONAL_BITS < FRACTIONAL_BITS)
      {
        const auto factor
            = ktl::max (intermediate_format::ADJUSTMENT_FACTOR,
                        static_cast<intermediate> (ADJUSTMENT_FACTOR));
        const auto shifted_value
            = saturate_multiply_as<intermediate> (promoted_value, factor);
        constexpr size_t delta
            = ADJUSTED_FRACTIONAL_BITS
              - intermediate_format::ADJUSTED_FRACTIONAL_BITS;
        const auto power = static_cast<intermediate> (
            ktl::make_unsigned_t<intermediate>{ 1 } << delta);
        const auto converted_value
            = saturate_multiply_as<integer> (shifted_value, power);
        return fixed_value<fixed_format>{ converted_value };
      }
    else
      {
        return fixed_value<fixed_format>{ clamp_cast<integer> (
            promoted_value) };
      }
  }

  // Conversion to the same format is a no-op.
  [[nodiscard]] static constexpr fixed_value<fixed_format>
  convert (fixed_value<fixed_format> value) noexcept
  {
    return value;
  }
};

} // namespace ffl

#endif // FFL_FIXED_FORMAT_H
