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
// Type-safe bitwise operators for scoped flag enums.

#ifndef KBL_ENUM_BITS_H
#define KBL_ENUM_BITS_H

#include <ktl/type_traits.h>
#include <ktl/utility.h>

// Opt an enum into bitwise flag operators through an ADL-discovered tag.
#define KBL_ENABLE_ENUM_BITS(EnumType)                                        \
  static_assert (ktl::is_enum_v<EnumType>,                                    \
                 "KBL_ENABLE_ENUM_BITS requires an enum type");               \
  [[maybe_unused]] inline constexpr bool                                      \
  kbl_enum_bits_tag (const EnumType &)                                        \
  {                                                                           \
    return true;                                                              \
  }

namespace kbl::detail
{

template <typename T>
using enum_bits_tag = decltype (kbl_enum_bits_tag (ktl::declval<const T> ()));

template <typename T, typename = void>
struct is_enum_bits : ktl::false_type
{
};

template <typename T>
struct is_enum_bits<T, ktl::void_t<enum_bits_tag<T>>> : ktl::true_type
{
};

template <typename T>
inline constexpr bool is_enum_bits_v =
    ktl::is_enum_v<T> && is_enum_bits<T>::value;

} // namespace kbl::detail

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
[[nodiscard]] constexpr T
operator| (T lhs, T rhs) noexcept
{
  return static_cast<T> (ktl::to_underlying (lhs)
                         | ktl::to_underlying (rhs));
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
[[nodiscard]] constexpr T
operator& (T lhs, T rhs) noexcept
{
  return static_cast<T> (ktl::to_underlying (lhs)
                         & ktl::to_underlying (rhs));
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
[[nodiscard]] constexpr T
operator^ (T lhs, T rhs) noexcept
{
  return static_cast<T> (ktl::to_underlying (lhs)
                         ^ ktl::to_underlying (rhs));
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
[[nodiscard]] constexpr T
operator~ (T value) noexcept
{
  return static_cast<T> (~ktl::to_underlying (value));
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
[[nodiscard]] constexpr bool
operator! (T value) noexcept
{
  return !ktl::to_underlying (value);
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
constexpr T &
operator|= (T &lhs, T rhs) noexcept
{
  lhs = lhs | rhs;
  return lhs;
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
constexpr T &
operator&= (T &lhs, T rhs) noexcept
{
  lhs = lhs & rhs;
  return lhs;
}

template <typename T>
  requires (kbl::detail::is_enum_bits_v<T>)
constexpr T &
operator^= (T &lhs, T rhs) noexcept
{
  lhs = lhs ^ rhs;
  return lhs;
}

namespace kbl
{

template <typename Enum>
requires (ktl::is_enum_v<Enum>)
[[nodiscard]] constexpr bool
has_flag (Enum value, Enum flag) noexcept
{
  return (ktl::to_underlying (value) & ktl::to_underlying (flag))
         == ktl::to_underlying (flag);
}

template <typename Enum>
requires (ktl::is_enum_v<Enum>)
[[nodiscard]] constexpr bool
has_any_flag (Enum value, Enum mask) noexcept
{
  return (ktl::to_underlying (value) & ktl::to_underlying (mask)) != 0;
}

} // namespace kbl

#endif // KBL_ENUM_BITS_H
