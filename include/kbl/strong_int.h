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
// Strongly typed wrapper around an integer type.

#ifndef KBL_STRONG_INT_H
#define KBL_STRONG_INT_H

#include <ktl/type_traits.h>

// Create a wrapper around |base_type| named |type_name|.
#define KBL_DEFINE_STRONG_INT(type_name, base_type)                           \
  struct type_name##_strong_int_type_tag_                                     \
  {                                                                           \
  };                                                                          \
  using type_name /* NOLINT(bugprone-macro-parentheses) */                    \
      = ::kbl::strong_int<type_name##_strong_int_type_tag_, base_type>;       \
  static_assert (sizeof (type_name) == sizeof (base_type))

namespace kbl
{

// strong_int is a strongly-typed wrapper around integer types that supports
// standard arithmetic operations.  Different types of strong_int do not
// implicitly convert, even where the underlying integral type would.
//
// strong_int provides the standard set of arithmetic operations, including
// basic arithmetic (such as `x + y`), bitwise operations (such as `x | y`),
// comparison operations (such as `x <= y`), and unary operators (such as
// `-x`, `~x`, `++x`, `x++`).
//
// For opaque integer types where arithmetic is not needed (such as handles or
// other identifiers), consider using a separate opaque integer type instead.
//
// strong_int types are the same size as the underlying type.
//
// Example:
//     KBL_DEFINE_STRONG_INT (cpu_count, uint64_t);
//     KBL_DEFINE_STRONG_INT (memory_bytes, uint64_t);
//     ...
//     cpu_count c1 (3);
//     cpu_count c2 (5);
//     memory_bytes m (4096);
//     c1 + 1;                          <-- Compile error: can't implicitly
//                                           convert 1 to cpu_count
//     c1 + cpu_count (1);              <-- Allowed
//     assert (c1 == 3);                <-- Compile error: can't implicitly
//                                           convert 1 to cpu_count
//     assert (c1.value () == 3);       <-- Allowed
//     assert (c1 != c2);               <-- Allowed
//     c1 = c2;                         <-- Allowed
//     m = c1;                          <-- Compile error
//
// Non-scalar arithmetic operations (addition, subtraction, etc) are allowed
// on strong_int types with other instances of the same strong_int type:
//
//     c1 + c2;                         <-- Allowed, producing the type
//                                           cpu_count.
//     c1 += c2;                        <-- Allowed
//     c1++;                            <-- Allowed
//     c1 + m;                          <-- Compile error: mixing cpu_count and
//                                           memory_bytes
//     c1 + 1;                          <-- Compile error: mixing cpu_count and
//                                           plain int.
//
// strong_int types also support scalar operations (multiplication, division,
// modulo, and shifting by plain integral types) by plain integral types:
//
//     cpu_count c (1);
//     auto cpu_count_value = c * 2;    <-- Allowed, producing the type
//                                           `cpu_count`.
//     c /= 2;                          <-- Allowed
//     c << 2;                          <-- Allowed
//
// Bitwise operators are supported on the generated type, though users must
// ensure that these operations are sensible.
//
// The full set of supported arithmetic operations are as follows:
//
//     strong_int + strong_int --> strong_int
//     strong_int - strong_int --> strong_int
//     strong_int & strong_int --> strong_int
//     strong_int | strong_int --> strong_int
//     strong_int ^ strong_int --> strong_int
//
//     strong_int * Value --> strong_int
//     Value * strong_int --> strong_int
//
//     strong_int / Value --> strong_int
//     strong_int / strong_int --> Value
//
//     strong_int % strong_int --> strong_int
//     strong_int % Value --> strong_int
//
//     strong_int << Value --> strong_int
//     strong_int >> Value --> strong_int
//
//     strong_int { <= | < | == | > | >= | != } strong_int --> bool
//
//     strong_int++
//     strong_int--
template <typename UniqueTagType, typename T> class strong_int
{
public:
  constexpr strong_int () = default;
  constexpr explicit strong_int (T value) : m_value (value) {}

  constexpr T
  value () const
  {
    return m_value;
  }

  // Define comparison operators.
#define KBL_STRONG_INT_COMPARISON_OP(op)                                      \
  friend constexpr bool operator op (const strong_int &lhs,                   \
                                     const strong_int &rhs)                   \
  {                                                                           \
    return lhs.m_value op rhs.m_value;                                        \
  }
  KBL_STRONG_INT_COMPARISON_OP (==)
  KBL_STRONG_INT_COMPARISON_OP (!=)
  KBL_STRONG_INT_COMPARISON_OP (<=)
  KBL_STRONG_INT_COMPARISON_OP (>=)
  KBL_STRONG_INT_COMPARISON_OP (<)
  KBL_STRONG_INT_COMPARISON_OP (>)
#undef KBL_STRONG_INT_COMPARISON_OP

  // Define binary operators where both the LHS and RHS are of the same
  // strong_int.
#define KBL_STRONG_INT_STRONG_STRONG_BINARY_OP(op)                            \
  friend constexpr strong_int operator op (const strong_int &lhs,             \
                                           const strong_int &rhs)             \
  {                                                                           \
    return strong_int (static_cast<T> (lhs.m_value op rhs.m_value));          \
  }                                                                           \
  constexpr strong_int &operator op## = (const strong_int &other)             \
  {                                                                           \
    m_value = static_cast<T> (m_value op other.m_value);                      \
    return *this;                                                             \
  }
  KBL_STRONG_INT_STRONG_STRONG_BINARY_OP (+)
  KBL_STRONG_INT_STRONG_STRONG_BINARY_OP (-)
  KBL_STRONG_INT_STRONG_STRONG_BINARY_OP (&)
  KBL_STRONG_INT_STRONG_STRONG_BINARY_OP (|)
  KBL_STRONG_INT_STRONG_STRONG_BINARY_OP (^)
  KBL_STRONG_INT_STRONG_STRONG_BINARY_OP (%)
#undef KBL_STRONG_INT_STRONG_STRONG_BINARY_OP

  // Define binary operations which can take place on a compatible numeric
  // type on the right hand side.
#define KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP(op)                           \
  friend constexpr strong_int operator op (const strong_int &lhs,             \
                                           const T &rhs)                      \
  {                                                                           \
    return strong_int (static_cast<T> (lhs.m_value op rhs));                  \
  }                                                                           \
  constexpr strong_int &operator op## = (const T &other)                      \
  {                                                                           \
    m_value = static_cast<T> (m_value op other);                              \
    return *this;                                                             \
  }
  KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP (/)
  KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP (*)
  KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP (%)
  KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP (<<)
  KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP (>>)
#undef KBL_STRONG_INT_STRONG_NUMERIC_BINARY_OP

  // T * strong_int.  The symmetrical case is implemented in the macro above.
  friend constexpr strong_int
  operator* (const T &lhs, const strong_int &rhs)
  {
    return strong_int (static_cast<T> (lhs * rhs.m_value));
  }

  // strong_int / strong_int == value_type.
  friend constexpr T
  operator/ (const strong_int &lhs, const strong_int &rhs)
  {
    return static_cast<T> (lhs.m_value / rhs.m_value);
  }

  // Define unary operations.
  constexpr strong_int &
  operator++ ()
  {
    ++m_value;
    return *this;
  }

  constexpr strong_int &
  operator-- ()
  {
    --m_value;
    return *this;
  }

  constexpr strong_int
  operator++ (int)
  {
    return strong_int (m_value++);
  }

  constexpr strong_int
  operator-- (int)
  {
    return strong_int (m_value--);
  }

  constexpr strong_int
  operator+ () const
  {
    return strong_int (static_cast<T> (+m_value));
  }

  constexpr strong_int
  operator- () const
  {
    return strong_int (static_cast<T> (-m_value));
  }

  constexpr strong_int
  operator~() const
  {
    return strong_int (static_cast<T> (~m_value));
  }

  // Truth testing.
  constexpr explicit
  operator bool () const
  {
    return m_value != 0;
  }

private:
  static_assert (ktl::is_integral_v<T>, "T must be an arithmetic type.");
  static_assert (!ktl::is_same_v<T, bool>,
                 "strong_int does not support bool.");

  T m_value = 0;
};

} // namespace kbl

#endif // KBL_STRONG_INT_H
