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
 */
// Freestanding C++23 <bit> subset for the Lume kernel.

#ifndef KTL_BIT_H
#define KTL_BIT_H

#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

enum class endian
{
  little = __ORDER_LITTLE_ENDIAN__, // NOLINT(readability-identifier-naming)
  big = __ORDER_BIG_ENDIAN__,       // NOLINT(readability-identifier-naming)
  native = __BYTE_ORDER__,          // NOLINT(readability-identifier-naming)
};

template <typename To, typename From>
requires (sizeof (To) == sizeof (From) && is_trivially_copyable_v<To>
          && is_trivially_copyable_v<From>)
[[nodiscard]] constexpr To
bit_cast (const From &from) noexcept
{
  return __builtin_bit_cast (To, from);
}

namespace detail
{

template <typename T>
inline constexpr bool is_unsigned_int_v
    = is_same_v<T, unsigned char> || is_same_v<T, unsigned short>
      || is_same_v<T, unsigned int> || is_same_v<T, unsigned long>
      || is_same_v<T, unsigned long long>;

template <typename T>
inline constexpr int bit_digits_v = static_cast<int> (sizeof (T) * 8);

} // namespace detail

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr int
countl_zero (T x) noexcept
{
  constexpr int digits = detail::bit_digits_v<T>;
  if (x == 0)
    {
      return digits;
    }

  if constexpr (sizeof (T) <= sizeof (unsigned int))
    {
      constexpr int diff = detail::bit_digits_v<unsigned int> - digits;
      return __builtin_clz (static_cast<unsigned int> (x)) - diff;
    }
  else if constexpr (sizeof (T) == sizeof (unsigned long))
    {
      return __builtin_clzl (static_cast<unsigned long> (x));
    }
  else
    {
      return __builtin_clzll (static_cast<unsigned long long> (x));
    }
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr int
countl_one (T x) noexcept
{
  return countl_zero (static_cast<T> (~x));
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr int
countr_zero (T x) noexcept
{
  constexpr int digits = detail::bit_digits_v<T>;
  if (x == 0)
    {
      return digits;
    }

  if constexpr (sizeof (T) <= sizeof (unsigned int))
    {
      return __builtin_ctz (static_cast<unsigned int> (x));
    }
  else if constexpr (sizeof (T) == sizeof (unsigned long))
    {
      return __builtin_ctzl (static_cast<unsigned long> (x));
    }
  else
    {
      return __builtin_ctzll (static_cast<unsigned long long> (x));
    }
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr int
countr_one (T x) noexcept
{
  return countr_zero (static_cast<T> (~x));
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr int
popcount (T x) noexcept
{
  if constexpr (sizeof (T) <= sizeof (unsigned int))
    {
      return __builtin_popcount (static_cast<unsigned int> (x));
    }
  else if constexpr (sizeof (T) == sizeof (unsigned long))
    {
      return __builtin_popcountl (static_cast<unsigned long> (x));
    }
  else
    {
      return __builtin_popcountll (static_cast<unsigned long long> (x));
    }
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr bool
has_single_bit (T x) noexcept
{
  return x != 0 && (x & (x - 1)) == 0;
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr int
bit_width (T x) noexcept
{
  return detail::bit_digits_v<T> - countl_zero (x);
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr T
bit_floor (T x) noexcept
{
  if (x == 0)
    {
      return 0;
    }
  return static_cast<T> (T{1} << (bit_width (x) - 1));
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr T
bit_ceil (T x) noexcept
{
  if (x <= 1)
    {
      return 1;
    }
  return static_cast<T> (T{1} << bit_width (static_cast<T> (x - 1)));
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr T
rotl (T x, int s) noexcept
{
  constexpr unsigned int digits = static_cast<unsigned int> (
      detail::bit_digits_v<T>);
  const unsigned int r = static_cast<unsigned int> (s) % digits;
  if (r == 0)
    {
      return x;
    }
  return static_cast<T> ((x << r) | (x >> (digits - r)));
}

template <typename T>
requires (detail::is_unsigned_int_v<T>)
[[nodiscard]] constexpr T
rotr (T x, int s) noexcept
{
  constexpr unsigned int digits = static_cast<unsigned int> (
      detail::bit_digits_v<T>);
  const unsigned int r = static_cast<unsigned int> (s) % digits;
  if (r == 0)
    {
      return x;
    }
  return static_cast<T> ((x >> r) | (x << (digits - r)));
}

template <typename T>
requires (is_integral_v<T>)
[[nodiscard]] constexpr T
byteswap (T value) noexcept
{
  if constexpr (sizeof (T) == 1)
    {
      return value;
    }
  else if constexpr (sizeof (T) == 2)
    {
      return static_cast<T> (
          __builtin_bswap16 (static_cast<uint16_t> (value)));
    }
  else if constexpr (sizeof (T) == 4)
    {
      return static_cast<T> (
          __builtin_bswap32 (static_cast<uint32_t> (value)));
    }
  else if constexpr (sizeof (T) == 8)
    {
      return static_cast<T> (
          __builtin_bswap64 (static_cast<uint64_t> (value)));
    }
}

} // namespace ktl

#endif // KTL_BIT_H
