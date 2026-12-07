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

template <typename T>
T
binary_gcd (T a, T b) noexcept
{
  LX_DEBUG_ASSERT (a != 0 && b != 0);

  uint8_t twos = 0;
  for (; ((a | b) & 1) == 0; ++twos)
    {
      a >>= 1;
      b >>= 1;
    }

  while ((a & 1) == 0)
    {
      a >>= 1;
    }

  do
    {
      while ((b & 1) == 0)
        {
          b >>= 1;
        }
      if (a > b)
        {
          ktl::swap (a, b);
        }
      b = b - a;
    }
  while (b != 0);

  return static_cast<T> (a << twos);
}

template <ratio::round RoundDir, uint64_t OverflowLimit64>
uint64_t
scale_uint64 (uint64_t value, uint32_t numerator,
              uint32_t denominator) noexcept
{
  static_assert (RoundDir == ratio::round::UP
                 || RoundDir == ratio::round::DOWN);
  constexpr uint64_t low_32_bits = 0xFFFFFFFFULL;

  uint64_t high = static_cast<uint64_t> (numerator) * (value >> 32U);
  uint64_t low = static_cast<uint64_t> (numerator) * (value & low_32_bits);

  high += low >> 32U;
  low &= low_32_bits;

  uint64_t high_q = high / denominator;
  uint64_t high_r = high % denominator;

  constexpr uint64_t overflow_limit_32 = OverflowLimit64 >> 32U;
  if (high_q > overflow_limit_32)
    {
      return OverflowLimit64;
    }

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

      for (uint32_t i = 1; i <= 32; ++i)
        {
          uint64_t rounded_numerator
              = (numerator + (uint64_t{ 1 } << (i - 1))) >> i;
          uint64_t rounded_denominator
              = (denominator + (uint64_t{ 1 } << (i - 1))) >> i;

          if (rounded_denominator == 0)
            {
              *product_numerator = ktl::numeric_limits<uint32_t>::max ();
              *product_denominator = 1;
              return;
            }

          if (rounded_numerator == 0)
            {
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

template void ratio::reduce<uint32_t> (uint32_t *, uint32_t *) noexcept;
template void ratio::reduce<uint64_t> (uint64_t *, uint64_t *) noexcept;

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
