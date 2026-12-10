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
 * Adapted from Fuchsia Zircon's acpi_lite/binary_reader.h (MIT license).
 */
// Bounds-checked reader for packed variable-length ACPI structures.

#ifndef LIB_ACPI_LITE_BINARY_READER_H
#define LIB_ACPI_LITE_BINARY_READER_H

#include <ktl/span.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace acpi_lite
{

// Light-weight class for decoding structs in a safe manner.
//
// Each operation returns a pointer to a valid struct or nullptr indicating
// that the read would return an invalid structure, such as a structure out of
// bounds of the original input buffer.
//
// binary_reader supports a common requirement in ACPI of variable-length
// structures, where a struct consists of a header followed by a payload. To
// support such structures, we require a |size| method returning the size of
// the header + payload.
//
// Successful reads consume bytes from the buffer, while failed reads don't
// modify internal state.
class binary_reader
{
public:
  binary_reader () = default;

  // Construct a binary_reader from the given span.
  explicit binary_reader (ktl::span<const uint8_t> data) noexcept
      : m_buffer (data)
  {
  }

  // Construct a binary_reader from the given pointer / size pair.
  explicit binary_reader (const void *data, size_t size) noexcept
      : m_buffer (reinterpret_cast<const uint8_t *> (data), size)
  {
  }

  // Construct a binary_reader from a valid structure with a size() method.
  template <typename T>
  static binary_reader
  from_variable_sized_struct (const T *header) noexcept
  {
    return binary_reader (reinterpret_cast<const uint8_t *> (header),
                          header->size ());
  }

  // Construct a binary_reader from a class with a size() method, skipping the
  // header T.
  template <typename T>
  static binary_reader
  from_payload_of_struct (const T *header) noexcept
  {
    binary_reader result (reinterpret_cast<const uint8_t *> (header),
                          header->size ());
    if (result.m_buffer.size_bytes () >= sizeof (T))
      {
        result.m_buffer = result.m_buffer.subspan (sizeof (T));
      }
    else
      {
        result.m_buffer = {};
      }
    return result;
  }

  // read a fixed-length structure.
  template <typename T>
  const T *
  read_fixed_length () noexcept
  {
    static_assert (alignof (T) == 1,
                   "can only safely read types with alignof (T) == 1");
    if (m_buffer.size_bytes () < sizeof (T))
      {
        return nullptr;
      }
    const auto *result = reinterpret_cast<const T *> (m_buffer.data ());
    m_buffer = m_buffer.subspan (sizeof (T));
    return result;
  }

  // read a variable length structure, where the size is determined by
  // T::size().
  template <typename T>
  const T *
  read () noexcept
  {
    static_assert (alignof (T) == 1,
                   "can only safely read types with alignof (T) == 1");
    if (m_buffer.size_bytes () < sizeof (T))
      {
        return nullptr;
      }
    const auto *ptr = reinterpret_cast<const T *> (m_buffer.data ());
    // read the desired size.
    //
    // The reported size must be at least sizeof(T), and must not be larger
    // than the number of bytes we have left in our buffer.
    size_t desired_size = ptr->size ();
    if (desired_size < sizeof (T) || desired_size > m_buffer.size_bytes ())
      {
        return nullptr;
      }
    // Consume the bytes, and return the header.
    m_buffer = m_buffer.subspan (desired_size);
    return ptr;
  }

  // Discard the given number of bytes.
  //
  // return true if the bytes could be discarded, or false if there are
  // insufficient bytes.
  bool
  skip_bytes (size_t bytes) noexcept
  {
    if (m_buffer.size () < bytes)
      {
        return false;
      }
    m_buffer = m_buffer.subspan (bytes);
    return true;
  }

  [[nodiscard]] bool
  empty () const noexcept
  {
    return m_buffer.empty ();
  }

private:
  ktl::span<const uint8_t> m_buffer;
};

// Convert a pointer to type |Src| to a pointer of type |Dest|, ensuring that
// the size of |Src| is valid.
//
// We require that the type |Dest| has a field |header| at offset 0 of type
// |Src|.
template <typename Dest, typename Src>
const Dest *
downcast (const Src *src) noexcept
{
  static_assert (offsetof (Dest, header) == 0,
                 "expected field |header| at offset 0");
  static_assert (ktl::is_same_v<decltype (Dest::header), Src>,
                 "expected |Dest::header| type to match |Src|");
  if (src->size () < sizeof (Dest))
    {
      return nullptr;
    }
  return reinterpret_cast<const Dest *> (src);
}

// A "packed" type wraps a plain type, but instructs the compiler to treat it
// as unaligned data.
template <typename T> struct __attribute__ ((packed)) packed_value
{
  T value;
};

} // namespace acpi_lite

#endif // LIB_ACPI_LITE_BINARY_READER_H
