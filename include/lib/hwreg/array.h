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
 * Adapted from Fuchsia Zircon's hwreg/array.h (BSD-style license).
 */
// Array and page-table I/O providers for hwreg.

#ifndef HWREG_ARRAY_H
#define HWREG_ARRAY_H

#include <lib/hwreg/internal.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <ktl/span.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace hwreg
{

// IoProvider backed by a ktl::span of ElementType (e.g., page table entries).
// The hwreg `offset` argument is used as an element index into the span.
//
// Example:
//   hwreg::array_io io{ktl::span (pt_entries)};
//   pte_reg::get (idx).read_from (&io).set_valid (1).write_to (&io);
template <typename ElementType, size_t ElementCount = ktl::dynamic_extent,
          typename Ref = ElementType &>
class array_io
{
public:
  using span_type = ktl::span<ElementType, ElementCount>;

  constexpr explicit array_io (span_type array) noexcept : m_array (array) {}

  [[nodiscard]] constexpr span_type
  get () const noexcept
  {
    return m_array;
  }

  template <typename IntType>
  constexpr void
  write (IntType val, uint32_t offset) const noexcept
  {
    static_assert (ktl::is_same_v<IntType, ElementType>,
                   "hwreg::array_io<T> supports write<T> only");
    at (offset) = val;
  }

  template <typename IntType>
  [[nodiscard]] constexpr IntType
  read (uint32_t offset) const noexcept
  {
    static_assert (ktl::is_same_v<IntType, ElementType>,
                   "hwreg::array_io<T> supports read<T> only");
    return static_cast<ElementType> (at (offset));
  }

private:
  constexpr Ref
  at (uint32_t offset) const noexcept
  {
    if constexpr (ktl::is_reference_v<Ref>)
      {
        return static_cast<Ref> (m_array[offset]);
      }
    else
      {
        return Ref{ m_array[offset] };
      }
  }

  span_type m_array;
};

template <typename ElementType, size_t ElementCount>
array_io (ktl::span<ElementType, ElementCount>)
    -> array_io<ElementType, ElementCount>;

// Like array_io, but accesses span elements through ktl::atomic_ref with
// the given MemoryOrder.
template <ktl::memory_order MemoryOrder> struct atomic_array
{
  template <typename ElementType, size_t ElementCount = ktl::dynamic_extent>
  struct io : public array_io<
                  ElementType, ElementCount,
                  internal::atomic_array_io_ref<ElementType, MemoryOrder>>
  {
    using array_io<
        ElementType, ElementCount,
        internal::atomic_array_io_ref<ElementType, MemoryOrder>>::array_io;
  };

  template <typename ElementType, size_t ElementCount>
  io (ktl::span<ElementType, ElementCount>) -> io<ElementType, ElementCount>;
};

// Storage aligned to its whole table size, producing array_io / atomic_io.
template <typename ElementType, size_t ElementCount>
struct aligned_table_storage
{
  [[nodiscard]] constexpr auto
  table () noexcept
  {
    return ktl::span (m_table);
  }

  [[nodiscard]] constexpr auto
  direct_io () noexcept
  {
    return hwreg::array_io<ElementType, ElementCount> (table ());
  }

  [[nodiscard]] constexpr auto
  atomic_io () noexcept
  {
    return hwreg::atomic_array<ktl::memory_order_relaxed>::io<ElementType,
                                                              ElementCount> (
        table ());
  }

private:
  using table_type = ktl::array<ElementType, ElementCount>;

  alignas (sizeof (table_type)) table_type m_table{};
};

} // namespace hwreg

#endif // HWREG_ARRAY_H
