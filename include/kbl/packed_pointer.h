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
// Pointer wrapper which stores a small value in pointer alignment bits.
//
// Adapted from Zircon's fbl/packed_pointer.h for Lume's freestanding KTL.

#ifndef KBL_PACKED_POINTER_H
#define KBL_PACKED_POINTER_H

#include <ktl/bit.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace kbl
{

namespace detail
{

template <typename T, size_t DataBits, bool CheckAlignment>
struct packed_pointer_alignment_validator
{
  static constexpr bool VALUE = true;
};

template <typename T, size_t DataBits>
struct packed_pointer_alignment_validator<T, DataBits, true>
{
  static constexpr bool VALUE = alignof (T) >= (1ul << DataBits);
};

} // namespace detail

// packed_pointer<T, data_bits, check_alignment> is a pointer wrapper that
// allows storing a small amount of data in the alignment bits of the pointer.
//
// The number of bits available for packing (data_bits) must be less than or
// equal to the number of trailing zero bits in the alignment of T.  For
// example, if alignof(T) == 8, then data_bits can be up to 3.
//
// packed_pointer provides a safety check at compile time to ensure that the
// requested number of data bits is compatible with the alignment of T.  It
// also provides runtime assertions (in debug builds) to ensure that the
// pointer passed to it is correctly aligned and that the data fits within the
// specified number of bits.
//
// In some cases, such as when T is an incomplete type (e.g. when
// packed_pointer is used as a member of T), the compile-time alignment check
// cannot be performed.  In these cases, check_alignment can be set to false to
// disable the check.
//
// Example usage:
//
//   struct alignas (8) my_struct { ... };
//   kbl::packed_pointer<my_struct, 3> ptr (my_struct_instance, 0x5);
//
//   my_struct *p = ptr.ptr ();  // returns my_struct_instance
//   uintptr_t d = ptr.data ();  // returns 0x5
//
template <typename T, size_t DataBits, bool CheckAlignment = true>
class packed_pointer
{
public:
  static_assert (DataBits > 0,
                 "packed_pointer requires at least one data bit");
  static_assert (DataBits < (sizeof (uintptr_t) * 8),
                 "Too many data bits requested");
  static_assert (
      detail::packed_pointer_alignment_validator<T, DataBits,
                                                 CheckAlignment>::VALUE,
      "T has insufficient alignment for the requested number of data bits");

  static constexpr uintptr_t DATA_MASK = (1ul << DataBits) - 1;
  static constexpr uintptr_t PTR_MASK = ~DATA_MASK;

  constexpr packed_pointer () = default;
  constexpr packed_pointer (decltype (nullptr)) : m_value (0) {}

  explicit packed_pointer (T *ptr) : m_value (ktl::bit_cast<uintptr_t> (ptr))
  {
    // Here (and elsewhere) we check that the pointer provided is correctly
    // aligned, even if check_alignment should have guaranteed this.  The
    // motivation is that although a T* with alignment bits set would be an
    // invalid pointer, this check serves to guard against callers misusing the
    // interface and pre-packing their data into the pointer, instead of using
    // the separate constructors and setters for manipulating pointer and data
    // independently.
    LX_DEBUG_ASSERT_MSG ((m_value & DATA_MASK) == 0,
                         "Pointer %p is not aligned to at least %zu bytes",
                         ptr, size_t{ 1 } << DataBits);
  }

  packed_pointer (T *ptr, uintptr_t data)
      : m_value (ktl::bit_cast<uintptr_t> (ptr) | data)
  {
    LX_DEBUG_ASSERT_MSG ((ktl::bit_cast<uintptr_t> (ptr) & DATA_MASK) == 0,
                         "Pointer %p is not aligned to at least %zu bytes",
                         ptr, size_t{ 1 } << DataBits);
    LX_DEBUG_ASSERT_MSG ((data & PTR_MASK) == 0, "Data %zu exceeds %zu bits",
                         data, DataBits);
  }

  packed_pointer (decltype (nullptr), uintptr_t data) : m_value (data)
  {
    LX_DEBUG_ASSERT_MSG ((data & PTR_MASK) == 0, "Data %zu exceeds %zu bits",
                         data, DataBits);
  }

  T *
  ptr () const
  {
    return ktl::bit_cast<T *> (m_value & PTR_MASK);
  }

  uintptr_t
  data () const
  {
    return m_value & DATA_MASK;
  }

  void
  set_ptr (T *ptr)
  {
    uintptr_t raw_ptr = ktl::bit_cast<uintptr_t> (ptr);
    LX_DEBUG_ASSERT_MSG ((raw_ptr & DATA_MASK) == 0,
                         "Pointer %p is not aligned to at least %zu bytes",
                         ptr, size_t{ 1 } << DataBits);
    m_value = (m_value & DATA_MASK) | raw_ptr;
  }

  void
  set_data (uintptr_t data)
  {
    LX_DEBUG_ASSERT_MSG ((data & PTR_MASK) == 0, "Data %zu exceeds %zu bits",
                         data, DataBits);
    m_value = (m_value & PTR_MASK) | data;
  }

  void
  reset ()
  {
    m_value = 0;
  }

  // Pointer semantics.
  T &
  operator* () const
  {
    return *ptr ();
  }

  T *
  operator->() const
  {
    return ptr ();
  }

  explicit
  operator bool () const
  {
    return ptr () != nullptr;
  }

  // Comparison operators.
  bool
  operator== (const packed_pointer &other) const
  {
    return m_value == other.m_value;
  }

  bool
  operator== (decltype (nullptr)) const
  {
    return ptr () == nullptr;
  }

private:
  uintptr_t m_value = 0;
};

} // namespace kbl

#endif // KBL_PACKED_POINTER_H
