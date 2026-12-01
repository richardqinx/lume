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
// Bit extraction and safe numeric bitfield wrappers.
//
// Adapted from Zircon's fbl/bits.h for Lume's freestanding KTL.

#ifndef KBL_BITS_H
#define KBL_BITS_H

#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace kbl
{

// Extracts the bit range [HighBit:LowBit] (inclusive) from a numerical input.
template <size_t HighBit, size_t LowBit, typename ReturnType,
          typename SourceType>
constexpr inline ReturnType
extract_bits (SourceType input)
{
  // +1 for inclusivity of the upper bound.
  constexpr auto bit_count = HighBit + 1 - LowBit;

  static_assert (HighBit >= LowBit,
                 "High bit must be greater or equal to low bit.");
  static_assert (HighBit < (sizeof (SourceType) * 8),
                 "Source value ends before high bit");
  static_assert (bit_count <= (sizeof (ReturnType) * 8),
                 "Return type is not large enough to hold requested bits.");
  if constexpr (bit_count == (sizeof (SourceType) * 8))
    {
      return static_cast<ReturnType> (input);
    }
  else
    {
      auto pow2 = static_cast<SourceType> (1) << bit_count;
      return static_cast<ReturnType> ((input >> LowBit) & (pow2 - 1));
    }
}

template <size_t Bit, typename ReturnType, typename SourceType>
constexpr inline ReturnType
extract_bit (SourceType input)
{
  return extract_bits<Bit, Bit, ReturnType, SourceType> (input);
}

// The following contains safe wrappers for numeric bitfields.  You can read
// or write to the members which in the general case is undefined behavior.
// However, the standard carves a special exception for types that are
// standard-layout as long as they share a common initial sequence which is
// defined (C++11) as:
// "Two standard-layout structs share a common initial sequence if
// corresponding members have layout-compatible types and both are bit-fields
// with the same width for a sequence of one or more initial members."
//
// You can use this code without macros.  To do so the code should look
// something like this:
//
//      union my_class {
//          uint32_t full_value = initial_value;    // optional
//          kbl::bit_field_member<uint32_t, 0, 3> member1;
//          kbl::bit_field_member<uint32_t, 3, 2> member2;
//          ...
//          kbl::bit_field_member<uint32_t, p, q> memberN;
//      };
//
//  All the members should be one 'T' type and the union should not include any
//  other object.
//
//  The macros simply remove the risk of accidentally violating the rules at
//  the price of ugly looking code:
//
//      KBL_BITFIELD_DEF_START(my_class, uint32_t)
//          KBL_BITFIELD_MEMBER(member1, 0, 3);
//          KBL_BITFIELD_MEMBER(member2, 4, 2);
//          ...
//          KBL_BITFIELD_MEMBER(memberN, p, q);
//      KBL_BITFIELD_DEF_END ();
//
//   The usage is simple.  It behaves as a set of unsigned integers with
//   reduced ranges that are packed efficiently:
//
//   my_class options (initial_opts);
//   ....
//   options.member1 = 5u;
//   options.member2 = 3u;
//   ....
//   if (options.member1 < 4u) { ..}
//   ....
//   uint32_t copy = options;
//
template <typename T, size_t Offset, size_t BitCount> class bit_field_member
{
public:
  static_assert (ktl::is_unsigned_v<T>, "bitfield type must be unsigned");
  static_assert (Offset + BitCount <= (sizeof (T) * 8u),
                 "offset or count is too large");

  static constexpr T MAXIMUM = (BitCount == (sizeof (T) * 8u))
                                   ? static_cast<T> (~T (0))
                                   : static_cast<T> ((T (1) << BitCount) - 1);
  static constexpr T MASK = static_cast<T> (MAXIMUM << Offset);

  constexpr T
  maximum () const
  {
    return MAXIMUM;
  }

  constexpr
  operator T () const
  {
    return (m_value >> Offset) & MAXIMUM;
  }

  constexpr bit_field_member &
  operator= (T new_value)
  {
    LX_ASSERT (new_value <= MAXIMUM);
    // Subtle code ahead!
    // In typical usage, the storage for type m_value will be a member of a
    // union and not necessarily the active union member.  C++11 [class.union]
    // permits inspection of non-active members so long as the union follows
    // other rules which we already rely on to read the value of the bitfield
    // and compute a new value.
    T temp = static_cast<T> ((m_value & ~MASK) | (new_value << Offset));
    // Now that we have a new value, we need to write it to the underlying
    // storage.  Since m_value may not be the active union member we can't
    // assign directly but we can __builtin_memcpy() into the storage holding
    // the value.  See issue 38296 for an example of direct assignment
    // producing the wrong result.
    __builtin_memcpy (&m_value, &temp, sizeof (T));
    return *this;
  }

  constexpr bit_field_member () = default;

  constexpr bit_field_member &
  operator= (const bit_field_member &other)
  {
    T new_value = other;
    *this = new_value;
    return *this;
  }

  constexpr bit_field_member (const bit_field_member &other) = default;

private:
  T m_value;
};

#define KBL_BITFIELD_DEF_START(TypeName, Type)                                \
  union TypeName /* NOLINT(bugprone-macro-parentheses) */                     \
  {                                                                           \
    static_assert (ktl::is_standard_layout_v<Type>,                           \
                   "Storage type in bitfield union must be standard layout"); \
    using value_type = Type;                                                  \
    value_type value;                                                         \
    constexpr explicit TypeName (Type v = 0) : value (v) {}                   \
    constexpr TypeName & /* NOLINT(bugprone-macro-parentheses) */             \
    operator= (Type v)                                                        \
    {                                                                         \
      value = v;                                                              \
      return *this;                                                           \
    }                                                                         \
    constexpr                                                                 \
    operator Type &() /* NOLINT(bugprone-macro-parentheses) */                \
    {                                                                         \
      return value;                                                           \
    }                                                                         \
    constexpr                                                                 \
    operator Type () const                                                    \
    {                                                                         \
      return value;                                                           \
    }

#define KBL_BITFIELD_MEMBER(MemberName, offset, bits)                         \
  static_assert (ktl::is_standard_layout_v<                                   \
                 kbl::bit_field_member<value_type, (offset), (bits)>>);       \
  kbl::bit_field_member<value_type, (offset), (bits)> MemberName

#define KBL_BITFIELD_DEF_END() }

} // namespace kbl

#endif // KBL_BITS_H
