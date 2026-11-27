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
// Freestanding C++23 <byte> subset for the Lume kernel.

#ifndef KTL_BYTE_H
#define KTL_BYTE_H

#include <ktl/type_traits.h>

namespace ktl
{

enum class byte : unsigned char
{
};

template <typename IntegerType>
  requires (is_integral_v<IntegerType>)
[[nodiscard]] constexpr IntegerType
to_integer (byte value) noexcept
{
  return static_cast<IntegerType> (value);
}

[[nodiscard]] constexpr byte
operator<< (byte value, int shift) noexcept
{
  return static_cast<byte> (static_cast<unsigned int> (value) << shift);
}

[[nodiscard]] constexpr byte
operator>> (byte value, int shift) noexcept
{
  return static_cast<byte> (static_cast<unsigned int> (value) >> shift);
}

[[nodiscard]] constexpr byte
operator& (byte lhs, byte rhs) noexcept
{
  return static_cast<byte> (static_cast<unsigned int> (lhs)
                            & static_cast<unsigned int> (rhs));
}

[[nodiscard]] constexpr byte
operator| (byte lhs, byte rhs) noexcept
{
  return static_cast<byte> (static_cast<unsigned int> (lhs)
                            | static_cast<unsigned int> (rhs));
}

[[nodiscard]] constexpr byte
operator^ (byte lhs, byte rhs) noexcept
{
  return static_cast<byte> (static_cast<unsigned int> (lhs)
                            ^ static_cast<unsigned int> (rhs));
}

[[nodiscard]] constexpr byte
operator~ (byte value) noexcept
{
  return static_cast<byte> (~static_cast<unsigned int> (value));
}

constexpr byte &
operator<<= (byte &value, int shift) noexcept
{
  value = value << shift;
  return value;
}

constexpr byte &
operator>>= (byte &value, int shift) noexcept
{
  value = value >> shift;
  return value;
}

constexpr byte &
operator&= (byte &lhs, byte rhs) noexcept
{
  lhs = lhs & rhs;
  return lhs;
}

constexpr byte &
operator|= (byte &lhs, byte rhs) noexcept
{
  lhs = lhs | rhs;
  return lhs;
}

constexpr byte &
operator^= (byte &lhs, byte rhs) noexcept
{
  lhs = lhs ^ rhs;
  return lhs;
}

} // namespace ktl

#endif // KTL_BYTE_H
