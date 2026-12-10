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
 * Adapted from Fuchsia Zircon's pretty/sizes.cc (BSD-style license).
 */
// Human-readable byte size formatting and parsing implementation.

#include <ctype.h>
#include <lume/assert.h>
#include <lib/pretty/cpp/sizes.h>
#include <lib/pretty/sizes.h>
#include <stdint.h>
#include <stdio.h>

namespace pretty
{
namespace
{

struct encoded_size
{
  // All numbers before the first '.'.
  ktl::string_view integral;
  // All numbers after the first '.'.
  ktl::string_view fractional;
  size_unit unit = size_unit::BYTES;
  uint64_t scale = 1;
};

ktl::optional<encoded_size>
process_formatted_string (ktl::string_view formatted) noexcept
{
  if (formatted.empty ())
    {
      return ktl::nullopt;
    }

  encoded_size encoded;
  if (!isdigit (static_cast<unsigned char> (formatted.back ())))
    {
      encoded.unit = static_cast<size_unit> (
          toupper (static_cast<unsigned char> (formatted.back ())));
      formatted.remove_suffix (1);

      // Look for the unit.
      switch (encoded.unit)
        {
        case size_unit::BYTES:
          encoded.scale = 1;
          break;
        case size_unit::KIB:
          encoded.scale <<= 10;
          break;
        case size_unit::MIB:
          encoded.scale <<= 20;
          break;
        case size_unit::GIB:
          encoded.scale <<= 30;
          break;
        case size_unit::TIB:
          encoded.scale <<= 40;
          break;
        case size_unit::PIB:
          encoded.scale <<= 50;
          break;
        case size_unit::EIB:
          encoded.scale <<= 60;
          break;
        default:
          return ktl::nullopt;
        }
    }

  size_t split_at = formatted.find ('.');
  encoded.integral = formatted;

  // Adjust substrings for presence of decimal values.
  if (split_at != ktl::string_view::npos)
    {
      encoded.integral = formatted.substr (0, split_at);
      if (__builtin_add_overflow (split_at, size_t{ 1 }, &split_at)
          || split_at == formatted.length ())
        {
          return ktl::nullopt;
        }
      encoded.fractional = formatted.substr (split_at);
      // "A.[unit]" with A being digit is still invalid.
      if (encoded.fractional.empty ())
        {
          return ktl::nullopt;
        }
    }

  if (encoded.integral.empty ())
    {
      return ktl::nullopt;
    }

  return encoded;
}

} // namespace

ktl::string_view
formatted_bytes::to_string (size_unit unit) noexcept
{
  switch (unit)
    {
    case size_unit::AUTO:
      break;
    case size_unit::BYTES:
      return "B";
    case size_unit::KIB:
      return "K";
    case size_unit::MIB:
      return "M";
    case size_unit::GIB:
      return "G";
    case size_unit::TIB:
      return "T";
    case size_unit::PIB:
      return "P";
    case size_unit::EIB:
      return "E";
    }
  return {};
}

ktl::optional<uint64_t>
parse_size_bytes (ktl::string_view formatted_bytes) noexcept
{
  auto encoded = process_formatted_string (formatted_bytes);
  if (!encoded)
    {
      return ktl::nullopt;
    }

  uint64_t integral = 0;
  uint64_t base_10 = 1;
  for (auto it = encoded->integral.rbegin (); it != encoded->integral.rend ();
       ++it)
    {
      char digit = *it;
      if (!isdigit (static_cast<unsigned char> (digit)))
        {
          return ktl::nullopt;
        }
      uint64_t val = static_cast<uint64_t> (digit - '0');
      uint64_t scaled_val = 0;
      if (__builtin_mul_overflow (val, base_10, &scaled_val)
          || __builtin_mul_overflow (scaled_val, encoded->scale, &scaled_val)
          || __builtin_add_overflow (integral, scaled_val, &integral))
        {
          return ktl::nullopt;
        }
      if (it + 1 != encoded->integral.rend ()
          && __builtin_mul_overflow (base_10, uint64_t{ 10 }, &base_10))
        {
          return ktl::nullopt;
        }
    }

  base_10 = 1;
  uint64_t carry = 0;
  // This loop provides software division, because for the larger units its is
  // quite possible to overflow when doing the scaling of the mantissa. if one
  // were to use the naive approach:
  //  * let m be the mantissa as an integer.
  //  * k the length of the mantissa.
  //  * u the scaling factor of the provided unit.
  //
  // The number of bytes encoded in the mantissa, can be calculated as:
  //     |m * u / 10^(k)|
  // The problem arises when |m| * |u| exceeds the capacity of 64 bits.
  uint64_t fractional = 0;
  for (char digit : encoded->fractional)
    {
      if (!isdigit (static_cast<unsigned char> (digit)))
        {
          return ktl::nullopt;
        }
      uint64_t val = static_cast<uint64_t> (digit - '0');
      if (__builtin_mul_overflow (base_10, uint64_t{ 10 }, &base_10))
        {
          return ktl::nullopt;
        }
      uint64_t scaled_value = val * encoded->scale;
      if (__builtin_add_overflow (fractional, scaled_value / base_10,
                                  &fractional))
        {
          return ktl::nullopt;
        }
      // Bring the carry from 10^-(i - 1) bytes to 10^-(i) bytes.
      carry = 10 * carry + (scaled_value % base_10);
      // Try to consume any part of the accumulated carry.
      uint64_t consumed_carry = carry / base_10;
      if (__builtin_add_overflow (fractional, consumed_carry, &fractional))
        {
          return ktl::nullopt;
        }
      // Adjust the units back again.
      carry %= base_10;
    }

  // At this point there should be no carry left, unless we were given a value
  // that is not byte aligned (Y.X bytes) where X is non zero, after applying
  // the proper scaling.
  if (carry != 0)
    {
      return ktl::nullopt;
    }

  uint64_t total = 0;
  if (__builtin_add_overflow (integral, fractional, &total))
    {
      return ktl::nullopt;
    }
  return total;
}

} // namespace pretty

namespace
{

size_t
rounding_divide (size_t n, size_t d) noexcept
{
  // if `n` is half way to the next multiple of `d`, we want to round up.
  // Otherwise, we truncate.
  bool round_up = ((n % d) >= (d / 2));
  return n / d + (round_up ? 1 : 0);
}

} // namespace

char *
format_size_fixed (char *str, size_t str_size, size_t bytes, char unit)
{
  static constexpr char UNITS[] = "BKMGTPE";
  static constexpr int NUM_UNITS = static_cast<int> (sizeof (UNITS) - 1);

  if (str_size == 0)
    {
      // Even if NULL.
      return str;
    }
  LX_DEBUG_ASSERT (str != nullptr);
  if (str_size == 1)
    {
      str[0] = '\0';
      return str;
    }

  char *orig_str = str;
  size_t orig_bytes = bytes;

  while (true)
    {
      int ui = 0;
      size_t divisor = 1;
      bool retry = false;

      // if we have a fixed (non-zero) unit, divide until we hit it.
      //
      // Otherwise, divide until we reach a unit that can express the value with 4
      // or fewer whole digits. - if we can express the value without a fraction
      // (it's a whole
      //   kibi/mebi/gibibyte), use the largest possible unit (e.g., favor
      //   "1M" over "1024k").
      // - Otherwise, favor more whole digits to retain precision (e.g.,
      //   favor "1025k" or "1025.0k" over "1.0M").
      while (unit != 0
                 ? UNITS[ui] != unit
                 : (bytes >= 10000 || (bytes != 0 && (bytes & 1023) == 0)))
        {
          ++ui;
          if (ui >= NUM_UNITS)
            {
              // We probably got an unknown unit. Fall back to a natural unit, but
              // leave a hint that something's wrong.
              LX_DEBUG_ASSERT (str_size > 1);
              *str++ = '?';
              --str_size;
              unit = 0;
              bytes = orig_bytes;
              retry = true;
              break;
            }
          bytes /= 1024;
          divisor *= 1024;
        }

      if (retry)
        {
          continue;
        }

      // if the chosen divisor divides the input value evenly, don't print out a
      // fractional part.
      if (orig_bytes % divisor == 0)
        {
          snprintf (str, str_size, "%zu%c", bytes, UNITS[ui]);
          return orig_str;
        }

      // We don't have an exact number, so print one unit of precision.
      //
      // Ideally we could just calculate:
      //
      //   sprintf("%0.1f\n", (double)orig_bytes / divisor)
      //
      // but want to avoid floating point. Instead, we separately calculate the two
      // parts using integer arithmetic.
      size_t int_part = orig_bytes / divisor;
      size_t fractional_part
          = rounding_divide ((orig_bytes % divisor) * 10, divisor);
      if (fractional_part >= 10)
        {
          // the fractional part rounded up to 10: carry it over to the integer part.
          fractional_part = 0;
          ++int_part;
        }
      snprintf (str, str_size, "%zu.%1zu%c", int_part, fractional_part,
                UNITS[ui]);
      return orig_str;
    }
}

char *
format_size (char *str, size_t str_size, size_t bytes)
{
  return format_size_fixed (str, str_size, bytes, 0);
}
