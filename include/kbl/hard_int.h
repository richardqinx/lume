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
// Strongly typed wrapper around an integral type.

#ifndef KBL_HARD_INT_H
#define KBL_HARD_INT_H

#include <ktl/type_traits.h>

// Create a wrapper around |base_type| named |type_name|.
#define KBL_DEFINE_HARD_INT(type_name, base_type)                             \
  struct type_name##_type_tag_                                                \
  {                                                                           \
  };                                                                          \
  using type_name /* NOLINT(bugprone-macro-parentheses) */                    \
      = ::kbl::hard_int<type_name##_type_tag_, base_type>;                    \
  static_assert (sizeof (type_name) == sizeof (base_type))

namespace kbl
{

// hard_int is a strongly-typed wrapper around integral types.  hard_ints do
// not implicitly convert even where the underlying integral type would.
// hard_int provides simple equality and a less-than operator (so the type can
// be used with ordered containers), but does not provide other comparison or
// arithmetic operations.
// C++23 rewrites != through operator==, without a separate inequality member.
//
// hard_int types are appropriate for opaque identifiers, such as database IDs,
// resource IDs, etc.  If arithmetic needs to be performed, consider instead
// using the strong_int type in <kbl/strong_int.h>.
//
// hard_int is the same size as the underlying integral type.
//
// Example:
//     KBL_DEFINE_HARD_INT (dog_id, uint64_t);
//     KBL_DEFINE_HARD_INT (cat_id, uint64_t);
//     ...
//     dog_id dog1 (40);
//     dog_id dog2 (100);
//     cat_id cat (451);
//     dog1 + 1;                      <-- Compile error
//     dog1 + dog2;                   <-- Compile error
//     assert (dog1 == 1);            <-- Compile error
//     assert (dog1 == dog2);         <-- Allowed
//     assert (dog1 != dog2);         <-- Allowed
//     assert (dog1.value () == 40);  <-- Allowed
//     dog1 = dog2;                   <-- Allowed
//     cat = dog1;                    <-- Compile error
template <typename UniqueTagType, typename T> class hard_int
{
public:
  constexpr hard_int () = default;
  constexpr explicit hard_int (T value) : m_value (value) {}

  constexpr T
  value () const
  {
    return m_value;
  }

  constexpr bool
  operator== (const hard_int &other) const
  {
    return m_value == other.m_value;
  }

  constexpr bool
  operator< (const hard_int &other) const
  {
    return m_value < other.m_value;
  }

private:
  static_assert (ktl::is_integral_v<T>, "T must be an integral type.");

  T m_value;
};

} // namespace kbl

#endif // KBL_HARD_INT_H
