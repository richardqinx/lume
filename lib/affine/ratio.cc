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
 * Adapted from Fuchsia Zircon's lib/affine/ratio.cc (BSD-style license).
 */
// Implementation of 32-bit rational reduction, product, and int64_t scaling.

#include <lib/affine/ratio.h>
#include <ktl/limits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <stdint.h>

namespace affine
{
namespace
{

// Calculates the greatest common divisor (factor) of two values.
template <typename T>
T
binary_gcd (T a, T b) noexcept
{
  LX_DEBUG_ASSERT (a != 0 && b != 0);

  // Remove and count the common factors of two before Euclid subtraction.
  uint8_t twos = 0;
  for (; ((a | b) & 1) == 0; ++twos)
    {
      a >>= 1;
      b >>= 1;
    }

  // Get rid of the non-common factors of 2 in a. a is non-zero, so this
  // terminates.
  while ((a & 1) == 0)
    {
      a >>= 1;
    }

  do
    {
      // Get rid of the non-common factors of 2 in b. b is non-zero, so this
      // terminates.
      while ((b & 1) == 0)
        {
          b >>= 1;
        }
      // Apply the Euclid subtraction method.
      if (a > b)
        {
          ktl::swap (a, b);
        }
      b = b - a;
    }
  while (b != 0);

  // Restore the common power of two to the odd greatest common divisor.
  return static_cast<T> (a << twos);
}

// Scale an unsigned magnitude by a 32-bit ratio, rounding as RoundDir selects.
// Clamp to OverflowLimit64 instead of producing an overflowing result.
template <ratio::round RoundDir, uint64_t OverflowLimit64>
uint64_t
scale_uint64 (uint64_t value, uint32_t numerator,
              uint32_t denominator) noexcept
{
  static_assert (RoundDir == ratio::round::UP
                 || RoundDir == ratio::round::DOWN);
  constexpr uint64_t low_32_bits = 0xFFFFFFFFULL;

  // Products of numerator and the high/low halves of value form a 96-bit
  // intermediate, without requiring a compiler-specific 128-bit type.
  uint64_t high = static_cast<uint64_t> (numerator) * (value >> 32U);
  uint64_t low = static_cast<uint64_t> (numerator) * (value & low_32_bits);

  // Ignoring overflow and remainder, the result we want is: ((high << 32) +
  // low) / denominator. Move the high end of low into the low end of high.
  high += low >> 32U;
  low &= low_32_bits;

  // Ignoring overflow and remainder, the result we want is still: ((high <<
  // 32) + low) / denominator. Compute the divmod of high/D
  uint64_t high_q = high / denominator;
  uint64_t high_r = high % denominator;

  // if high_q is larger than the overflow limit, then we can just get out now.
  // The overflow limit will be different depending on whether we are scaling a
  // non-negative number (0x7FFFFFFF) or a negative number (0x80000000)
  constexpr uint64_t overflow_limit_32 = OverflowLimit64 >> 32U;
  if (high_q > overflow_limit_32)
    {
      return OverflowLimit64;
    }

  // The remainder of high/D are the high bits of low. Or them in, and do the
  // divmod for the low portion
  low |= high_r << 32U;

  const uint64_t low_q = low / denominator;
  [[maybe_unused]] const uint64_t low_r = low % denominator;
  const uint64_t result = (high_q << 32U) | low_q;
  if (result >= OverflowLimit64)
    {
      return OverflowLimit64;
    }

  if constexpr (RoundDir == ratio::round::UP)
    {
      if (low_r != 0)
        {
          return result + 1;
        }
    }

  return result;
}

constexpr bool
fits_in_32_bits (uint64_t numerator, uint64_t denominator) noexcept
{
  return numerator <= ktl::numeric_limits<uint32_t>::max ()
         && denominator <= ktl::numeric_limits<uint32_t>::max ();
}

} // namespace

template <typename T>
void
ratio::reduce (T *numerator, T *denominator) noexcept
{
  LX_DEBUG_ASSERT (numerator != nullptr);
  LX_DEBUG_ASSERT (denominator != nullptr);
  LX_ASSERT (*denominator != 0);

  if (*numerator == 0)
    {
      *denominator = 1;
      return;
    }

  T gcd = binary_gcd (*numerator, *denominator);
  LX_DEBUG_ASSERT (gcd != 0);

  if (gcd == 1)
    {
      return;
    }

  *numerator = *numerator / gcd;
  *denominator = *denominator / gcd;
}

void
ratio::product (uint32_t a_numerator, uint32_t a_denominator,
                uint32_t b_numerator, uint32_t b_denominator,
                uint32_t *product_numerator, uint32_t *product_denominator,
                exact exact_mode) noexcept
{
  LX_DEBUG_ASSERT (product_numerator != nullptr);
  LX_DEBUG_ASSERT (product_denominator != nullptr);

  uint64_t numerator = static_cast<uint64_t> (a_numerator) * b_numerator;
  uint64_t denominator = static_cast<uint64_t> (a_denominator) * b_denominator;

  ratio::reduce (&numerator, &denominator);

  if (!fits_in_32_bits (numerator, denominator))
    {
      LX_ASSERT (exact_mode == exact::NO);

      // Try to find the best approximation of the ratio that we can. Our
      // approach is as follows. Figure out the number of bits to the right we
      // need to shift the numerator and denominator, rounding up or down in the
      // process, such that the result can be reduced to fit into 32 bits.
      //
      // This approach tends to beat out a just-shift-until-it-fits approach, as
      // well as an always-shift-then-reduce approach, but _none_ of these
      // approaches always finds the best solution.
      //
      // TODO(johngro) : figure out if it is reasonable to actually compute the
      // best solution. Alternatively, consider implementing a "just shift until
      // it fits" solution if the approximate results are good enough.
      //
      for (uint32_t i = 1; i <= 32; ++i)
        {
          // Produce a version of the numerator and denominator which have each
          // been divided by 2^i, rounding up/down as appropriate (instead of
          // truncating).
          uint64_t rounded_numerator
              = (numerator + (uint64_t{ 1 } << (i - 1))) >> i;
          uint64_t rounded_denominator
              = (denominator + (uint64_t{ 1 } << (i - 1))) >> i;

          if (rounded_denominator == 0)
            {
              // product is larger than we can represent. return the largest value we
              // can represent.
              *product_numerator = ktl::numeric_limits<uint32_t>::max ();
              *product_denominator = 1;
              return;
            }

          if (rounded_numerator == 0)
            {
              // product is smaller than we can represent. return 0.
              *product_numerator = 0;
              *product_denominator = 1;
              return;
            }

          ratio::reduce (&rounded_numerator, &rounded_denominator);
          if (fits_in_32_bits (rounded_numerator, rounded_denominator))
            {
              *product_numerator = static_cast<uint32_t> (rounded_numerator);
              *product_denominator
                  = static_cast<uint32_t> (rounded_denominator);
              return;
            }
        }
    }

  *product_numerator = static_cast<uint32_t> (numerator);
  *product_denominator = static_cast<uint32_t> (denominator);
}

template <ratio::round RoundBehavior>
int64_t
ratio::scale (int64_t value, uint32_t numerator, uint32_t denominator) noexcept
{
  LX_ASSERT (denominator != 0U);

  if (value >= 0)
    {
      // limit == 0x7FFFFFFFFFFFFFFF
      constexpr uint64_t limit
          = static_cast<uint64_t> (ktl::numeric_limits<int64_t>::max ());
      constexpr ratio::round round_dir
          = (RoundBehavior == ratio::round::DOWN
             || RoundBehavior == ratio::round::TOWARDS_ZERO)
                ? ratio::round::DOWN
                : ratio::round::UP;
      return static_cast<int64_t> (scale_uint64<round_dir, limit> (
          static_cast<uint64_t> (value), numerator, denominator));
    }

  // limit == 0x8000000000000000
  //
  // Note: We are attempting to pass the unsigned distance from zero into our
  // scale_uint64 function. In the case of negative numbers, we pass the
  // two's complement into the scale function, and then flip the sign again
  // on the way out.
  //
  // We are taking the advantage of the fact that the two's complement of min
  // is itself for any signed integer type, and that casting this value to an
  // unsigned integer of the same size properly produces the original value's
  // distance from zero. Clamping the limit to the distance of min from zero
  // means that saturated results will likewise get properly flipped back to
  // min during the return.
  //
  constexpr uint64_t limit
      = static_cast<uint64_t> (ktl::numeric_limits<int64_t>::min ());
  constexpr ratio::round round_dir
      = (RoundBehavior == ratio::round::DOWN
         || RoundBehavior == ratio::round::AWAY_FROM_ZERO)
            ? ratio::round::UP
            : ratio::round::DOWN;
  return static_cast<int64_t> (-scale_uint64<round_dir, limit> (
      -static_cast<uint64_t> (value), numerator, denominator));
}

// Explicit instantiation of the two supported types of ratio::reduce
template void ratio::reduce<uint32_t> (uint32_t *, uint32_t *) noexcept;
template void ratio::reduce<uint64_t> (uint64_t *, uint64_t *) noexcept;

// Explicit instantiation of the 4 supported types of ratio::scale
template int64_t ratio::scale<ratio::round::DOWN> (int64_t, uint32_t,
                                                   uint32_t) noexcept;
template int64_t ratio::scale<ratio::round::UP> (int64_t, uint32_t,
                                                 uint32_t) noexcept;
template int64_t ratio::scale<ratio::round::TOWARDS_ZERO> (int64_t, uint32_t,
                                                           uint32_t) noexcept;
template int64_t
ratio::scale<ratio::round::AWAY_FROM_ZERO> (int64_t, uint32_t,
                                            uint32_t) noexcept;

} // namespace affine
