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
#include <ktl/type_traits.h>
#include <linux/types.h>

namespace ktl
{

inline constexpr size_t dynamic_extent = static_cast<size_t> (-1);

namespace detail
{

template <typename From, typename To>
inline constexpr bool is_span_convertible_v
    = is_same_v<remove_cv_t<From>, remove_cv_t<To>>
      && (!is_const_v<From> || is_const_v<To>)
      && (!is_volatile_v<From> || is_volatile_v<To>);

} // namespace detail

template <typename T>
class span
{
public:
  using element_type = T;
  using value_type = remove_cv_t<T>;
  using size_type = size_t;
  using pointer = T *;
  using const_pointer = const T *;
  using reference = T &;
  using const_reference = const T &;
  using iterator = T *;

  constexpr span () noexcept = default;

  constexpr span (pointer ptr, size_type count) noexcept
      : m_data (ptr), m_size (count)
  {
  }

  constexpr span (pointer first, pointer last) noexcept
      : m_data (first), m_size (static_cast<size_type> (last - first))
  {
  }

  template <size_t N>
  constexpr span (element_type (&arr)[N]) noexcept : m_data (arr), m_size (N)
  {
  }

  template <typename U, size_t N>
  requires (detail::is_span_convertible_v<U, T>)
  constexpr span (array<U, N> &arr) noexcept
      : m_data (arr.data ()), m_size (N)
  {
  }

  template <typename U, size_t N>
  requires (detail::is_span_convertible_v<const U, T>)
  constexpr span (const array<U, N> &arr) noexcept
      : m_data (arr.data ()), m_size (N)
  {
  }

  template <typename U>
  requires (detail::is_span_convertible_v<U, T>)
  constexpr span (const span<U> &other) noexcept
      : m_data (other.data ()), m_size (other.size ())
  {
  }

  constexpr span (const span &) noexcept = default;
  constexpr span &operator= (const span &) noexcept = default;

  [[nodiscard]] constexpr pointer
  data () const noexcept
  {
    return m_data;
  }

  [[nodiscard]] constexpr size_type
  size () const noexcept
  {
    return m_size;
  }

  [[nodiscard]] constexpr size_type
  size_bytes () const noexcept
  {
    return m_size * sizeof (element_type);
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return m_size == 0;
  }

  [[nodiscard]] constexpr reference
  operator[] (size_type idx) const noexcept
  {
    return m_data[idx];
  }

  [[nodiscard]] constexpr reference
  front () const noexcept
  {
    return m_data[0];
  }

  [[nodiscard]] constexpr reference
  back () const noexcept
  {
    return m_data[m_size - 1];
  }

  [[nodiscard]] constexpr iterator
  begin () const noexcept
  {
    return m_data;
  }

  [[nodiscard]] constexpr iterator
  end () const noexcept
  {
    return m_data + m_size;
  }

  [[nodiscard]] constexpr span<element_type>
  first (size_type count) const noexcept
  {
    return span<element_type> (m_data, count);
  }

  [[nodiscard]] constexpr span<element_type>
  last (size_type count) const noexcept
  {
    return span<element_type> (m_data + (m_size - count), count);
  }

  [[nodiscard]] constexpr span<element_type>
  subspan (size_type offset, size_type count = dynamic_extent) const noexcept
  {
    const size_type rem = m_size - offset;
    const size_type len = (count == dynamic_extent || count > rem) ? rem
                                                                   : count;
    return span<element_type> (m_data + offset, len);
  }

private:
  pointer m_data = nullptr;
  size_type m_size = 0;
};

template <typename T, size_t N>
span (T (&)[N]) -> span<T>;

template <typename T, size_t N>
span (array<T, N> &) -> span<T>;

template <typename T, size_t N>
span (const array<T, N> &) -> span<const T>;

template <typename T>
[[nodiscard]] inline span<const unsigned char>
as_bytes (span<T> s) noexcept
{
  return span<const unsigned char> (
      reinterpret_cast<const unsigned char *> (s.data ()), s.size_bytes ());
}

template <typename T>
requires (!is_const_v<T>)
[[nodiscard]] inline span<unsigned char>
as_writable_bytes (span<T> s) noexcept
{
  return span<unsigned char> (reinterpret_cast<unsigned char *> (s.data ()),
                              s.size_bytes ());
}

} // namespace ktl

#endif // KTL_SPAN_H
