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
// Freestanding C++23 <span> subset for the Lume kernel.

#ifndef KTL_SPAN_H
#define KTL_SPAN_H

#include <ktl/array.h>
#include <ktl/byte.h>
#include <ktl/detail/verbose_abort.h>
#include <ktl/iterator.h>
#include <ktl/detail/ranges_core.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

inline constexpr size_t dynamic_extent = static_cast<size_t> (-1);

template <typename T, size_t Extent = dynamic_extent>
class span;

namespace detail
{

template <typename From, typename To>
inline constexpr bool is_span_convertible_v
    = is_same_v<remove_cv_t<From>, remove_cv_t<To>>
      && (!is_const_v<From> || is_const_v<To>)
      && (!is_volatile_v<From> || is_volatile_v<To>);

template <typename T>
inline constexpr bool is_ktl_span_v = false;

template <typename T, size_t Extent>
inline constexpr bool is_ktl_span_v<span<T, Extent>> = true;

template <typename T>
inline constexpr bool is_ktl_array_v = false;

template <typename T, size_t N>
inline constexpr bool is_ktl_array_v<array<T, N>> = true;

template <typename T, size_t Extent>
struct span_storage
{
  constexpr span_storage () noexcept = default;
  constexpr span_storage (T *ptr, size_t) noexcept : m_data (ptr) {}

  [[nodiscard]] constexpr T *
  data () const noexcept
  {
    return m_data;
  }

  [[nodiscard]] constexpr size_t
  size () const noexcept
  {
    return Extent;
  }

  T *m_data = nullptr;
};

template <typename T>
struct span_storage<T, dynamic_extent>
{
  constexpr span_storage () noexcept = default;
  constexpr span_storage (T *ptr, size_t count) noexcept
      : m_data (ptr), m_size (count)
  {
  }

  [[nodiscard]] constexpr T *
  data () const noexcept
  {
    return m_data;
  }

  [[nodiscard]] constexpr size_t
  size () const noexcept
  {
    return m_size;
  }

  T *m_data = nullptr;
  size_t m_size = 0;
};

} // namespace detail

template <typename T, size_t Extent>
class span
{
public:
  using element_type = T;
  using value_type = remove_cv_t<T>;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using pointer = T *;
  using const_pointer = const T *;
  using reference = T &;
  using const_reference = const T &;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = detail::reverse_iterator<iterator>;
  using const_reverse_iterator = detail::reverse_iterator<const_iterator>;

  static constexpr size_type extent = Extent;

  constexpr span () noexcept
    requires (Extent == dynamic_extent || Extent == 0)
  = default;

  constexpr explicit (Extent != dynamic_extent)
      span (pointer ptr, size_type count) noexcept
      : m_storage (ptr, count)
  {
  }

  constexpr explicit (Extent != dynamic_extent)
      span (pointer first, pointer last) noexcept
      : m_storage (first, static_cast<size_type> (last - first))
  {
  }

  template <size_t N>
    requires (Extent == dynamic_extent || Extent == N)
  constexpr span (element_type (&arr)[N]) noexcept : m_storage (arr, N)
  {
  }

  template <typename U, size_t N>
    requires ((Extent == dynamic_extent || Extent == N)
              && detail::is_span_convertible_v<U, T>)
  constexpr span (array<U, N> &arr) noexcept : m_storage (arr.data (), N)
  {
  }

  template <typename U, size_t N>
    requires ((Extent == dynamic_extent || Extent == N)
              && detail::is_span_convertible_v<const U, T>)
  constexpr span (const array<U, N> &arr) noexcept : m_storage (arr.data (), N)
  {
  }

  template <typename Range>
    requires (!detail::is_ktl_span_v<remove_cvref_t<Range>>
              && !detail::is_ktl_array_v<remove_cvref_t<Range>>
              && !is_array_v<remove_cvref_t<Range>>
              && requires (Range &&r) {
                   ktl::data (r);
                   ktl::size (r);
                 }
              && (ranges::borrowed_range<Range> || is_const_v<T>)
              && detail::is_span_convertible_v<
                  remove_pointer_t<decltype (ktl::data (declval<Range &> ()))>,
                  T>)
  constexpr explicit (Extent != dynamic_extent) span (Range &&range) noexcept
      : m_storage (ktl::data (range), ktl::size (range))
  {
  }

  template <typename U, size_t OtherExtent>
    requires ((Extent == dynamic_extent || OtherExtent == dynamic_extent
               || Extent == OtherExtent)
              && detail::is_span_convertible_v<U, T>)
  constexpr explicit (Extent != dynamic_extent
                      && OtherExtent == dynamic_extent)
      span (const span<U, OtherExtent> &other) noexcept
      : m_storage (other.data (), other.size ())
  {
  }

  constexpr span (const span &) noexcept = default;
  constexpr span &operator= (const span &) noexcept = default;

  [[nodiscard]] constexpr pointer
  data () const noexcept
  {
    return m_storage.data ();
  }

  [[nodiscard]] constexpr size_type
  size () const noexcept
  {
    return m_storage.size ();
  }

  [[nodiscard]] constexpr size_type
  size_bytes () const noexcept
  {
    return size () * sizeof (element_type);
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return size () == 0;
  }

  [[nodiscard]] constexpr reference
  operator[] (size_type idx) const noexcept
  {
    return data ()[idx];
  }

  [[nodiscard]] constexpr reference
  front () const noexcept
  {
    return data ()[0];
  }

  [[nodiscard]] constexpr reference
  back () const noexcept
  {
    return data ()[size () - 1];
  }

  [[nodiscard]] constexpr iterator
  begin () const noexcept
  {
    return data ();
  }

  [[nodiscard]] constexpr iterator
  end () const noexcept
  {
    return data () + size ();
  }

  [[nodiscard]] constexpr const_iterator
  cbegin () const noexcept
  {
    return data ();
  }

  [[nodiscard]] constexpr const_iterator
  cend () const noexcept
  {
    return data () + size ();
  }

  [[nodiscard]] constexpr reverse_iterator
  rbegin () const noexcept
  {
    return reverse_iterator (end ());
  }

  [[nodiscard]] constexpr reverse_iterator
  rend () const noexcept
  {
    return reverse_iterator (begin ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crbegin () const noexcept
  {
    return const_reverse_iterator (cend ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crend () const noexcept
  {
    return const_reverse_iterator (cbegin ());
  }

  template <size_t Count>
    requires (Extent == dynamic_extent || Count <= Extent)
  [[nodiscard]] constexpr span<element_type, Count>
  first () const noexcept
  {
    return span<element_type, Count> (data (), Count);
  }

  [[nodiscard]] constexpr span<element_type, dynamic_extent>
  first (size_type count) const noexcept
  {
    return span<element_type, dynamic_extent> (data (), count);
  }

  template <size_t Count>
    requires (Extent == dynamic_extent || Count <= Extent)
  [[nodiscard]] constexpr span<element_type, Count>
  last () const noexcept
  {
    return span<element_type, Count> (data () + (size () - Count), Count);
  }

  [[nodiscard]] constexpr span<element_type, dynamic_extent>
  last (size_type count) const noexcept
  {
    return span<element_type, dynamic_extent> (data () + (size () - count),
                                               count);
  }

  template <size_t Offset, size_t Count = dynamic_extent>
    requires ((Extent == dynamic_extent || Offset <= Extent)
              && (Count == dynamic_extent || Extent == dynamic_extent
                  || Count <= Extent - Offset))
  [[nodiscard]] constexpr auto
  subspan () const noexcept
  {
    constexpr size_t SubExtent
        = Count != dynamic_extent
              ? Count
              : (Extent != dynamic_extent ? Extent - Offset : dynamic_extent);
    const size_type len
        = Count != dynamic_extent ? Count : size () - Offset;
    return span<element_type, SubExtent> (data () + Offset, len);
  }

  [[nodiscard]] constexpr span<element_type, dynamic_extent>
  subspan (size_type offset, size_type count = dynamic_extent) const noexcept
  {
    const size_type rem = size () - offset;
    const size_type len = (count == dynamic_extent || count > rem) ? rem
                                                                   : count;
    return span<element_type, dynamic_extent> (data () + offset, len);
  }

private:
  detail::span_storage<T, Extent> m_storage;
};

template <typename T, size_t Extent>
inline constexpr bool ranges::enable_borrowed_range<span<T, Extent>> = true;

template <typename T, size_t N>
span (T (&)[N]) -> span<T, N>;

template <typename T, size_t N>
span (array<T, N> &) -> span<T, N>;

template <typename T, size_t N>
span (const array<T, N> &) -> span<const T, N>;

template <typename T>
span (T *, size_t) -> span<T>;

template <typename T>
span (T *, T *) -> span<T>;

template <typename T, size_t N>
[[nodiscard]] constexpr inline auto
as_bytes (span<T, N> s) noexcept
{
  constexpr size_t ByteExtent
      = (N == dynamic_extent) ? dynamic_extent : N * sizeof (T);
  return span<const byte, ByteExtent> (
      reinterpret_cast<const byte *> (s.data ()), s.size_bytes ());
}

template <typename T, size_t N>
  requires (!is_const_v<T>)
[[nodiscard]] constexpr inline auto
as_writable_bytes (span<T, N> s) noexcept
{
  constexpr size_t ByteExtent
      = (N == dynamic_extent) ? dynamic_extent : N * sizeof (T);
  return span<byte, ByteExtent> (reinterpret_cast<byte *> (s.data ()),
                                 s.size_bytes ());
}

} // namespace ktl

#endif // KTL_SPAN_H
