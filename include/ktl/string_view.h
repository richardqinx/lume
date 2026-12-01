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
// Freestanding C++23 <string_view> subset for the Lume kernel.

#ifndef KTL_STRING_VIEW_H
#define KTL_STRING_VIEW_H

#include <ktl/detail/verbose_abort.h>
#include <ktl/iterator.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

class string_view
{
public:
  using value_type = char;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using pointer = char *;
  using const_pointer = const char *;
  using reference = char &;
  using const_reference = const char &;
  using const_iterator = const char *;
  using iterator = const_iterator;
  using const_reverse_iterator = ktl::reverse_iterator<const_iterator>;
  using reverse_iterator = const_reverse_iterator;

  static constexpr size_type npos = static_cast<size_type> (-1);

  constexpr string_view () noexcept = default;
  constexpr string_view (const string_view &) noexcept = default;
  constexpr string_view &operator= (const string_view &) noexcept = default;

  constexpr string_view (const char *s, size_type count) noexcept
      : m_data (s), m_size (count)
  {
  }

  constexpr string_view (const char *s) noexcept
      : m_data (s), m_size (cstr_len (s))
  {
  }

  constexpr string_view (const char *first, const char *last) noexcept
      : m_data (first), m_size (static_cast<size_type> (last - first))
  {
  }

  string_view (decltype (nullptr)) = delete;

  [[nodiscard]] constexpr const_pointer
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
  length () const noexcept
  {
    return m_size;
  }

  [[nodiscard]] constexpr size_type
  max_size () const noexcept
  {
    return npos - 1;
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return m_size == 0;
  }

  [[nodiscard]] constexpr const_reference
  operator[] (size_type pos) const noexcept
  {
    return m_data[pos];
  }

  [[nodiscard]] constexpr const_reference
  at (size_type pos) const noexcept
  {
    if (pos >= m_size)
      {
        detail::__ktl_verbose_abort ("ktl::string_view::at: out of bounds");
      }
    return m_data[pos];
  }

  [[nodiscard]] constexpr const_reference
  front () const noexcept
  {
    return m_data[0];
  }

  [[nodiscard]] constexpr const_reference
  back () const noexcept
  {
    return m_data[m_size - 1];
  }

  [[nodiscard]] constexpr const_iterator
  begin () const noexcept
  {
    return m_data;
  }

  [[nodiscard]] constexpr const_iterator
  cbegin () const noexcept
  {
    return m_data;
  }

  [[nodiscard]] constexpr const_iterator
  end () const noexcept
  {
    return m_data + m_size;
  }

  [[nodiscard]] constexpr const_iterator
  cend () const noexcept
  {
    return m_data + m_size;
  }

  [[nodiscard]] constexpr const_reverse_iterator
  rbegin () const noexcept
  {
    return const_reverse_iterator (end ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crbegin () const noexcept
  {
    return const_reverse_iterator (cend ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  rend () const noexcept
  {
    return const_reverse_iterator (begin ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crend () const noexcept
  {
    return const_reverse_iterator (cbegin ());
  }

  constexpr void
  remove_prefix (size_type n) noexcept
  {
    m_data += n;
    m_size -= n;
  }

  constexpr void
  remove_suffix (size_type n) noexcept
  {
    m_size -= n;
  }

  constexpr void
  swap (string_view &other) noexcept
  {
    ktl::swap (m_data, other.m_data);
    ktl::swap (m_size, other.m_size);
  }

  constexpr size_type
  copy (char *dest, size_type count, size_type pos = 0) const noexcept
  {
    if (pos > m_size)
      {
        detail::__ktl_verbose_abort ("ktl::string_view::copy: out of bounds");
      }
    if (pos == m_size)
      {
        return 0;
      }
    const size_type rem = m_size - pos;
    const size_type len = count < rem ? count : rem;
    for (size_type i = 0; i < len; ++i)
      {
        dest[i] = m_data[pos + i];
      }
    return len;
  }

  [[nodiscard]] constexpr string_view
  substr (size_type pos = 0, size_type count = npos) const noexcept
  {
    if (pos > m_size)
      {
        detail::__ktl_verbose_abort ("ktl::string_view::substr: out of bounds");
      }
    if (pos == m_size)
      {
        return string_view (m_data, size_type (0));
      }
    const size_type rem = m_size - pos;
    const size_type len = count < rem ? count : rem;
    return string_view (m_data + pos, len);
  }

  [[nodiscard]] constexpr int
  compare (string_view other) const noexcept
  {
    const size_type min_len = m_size < other.m_size ? m_size : other.m_size;
    for (size_type i = 0; i < min_len; ++i)
      {
        const unsigned char a = static_cast<unsigned char> (m_data[i]);
        const unsigned char b = static_cast<unsigned char> (other.m_data[i]);
        if (a != b)
          {
            return a < b ? -1 : 1;
          }
      }
    if (m_size < other.m_size)
      {
        return -1;
      }
    if (m_size > other.m_size)
      {
        return 1;
      }
    return 0;
  }

  [[nodiscard]] constexpr int
  compare (size_type pos1, size_type count1, string_view other) const noexcept
  {
    return substr (pos1, count1).compare (other);
  }

  [[nodiscard]] constexpr bool
  starts_with (string_view prefix) const noexcept
  {
    return m_size >= prefix.m_size && substr (0, prefix.m_size) == prefix;
  }

  [[nodiscard]] constexpr bool
  starts_with (char ch) const noexcept
  {
    return !empty () && front () == ch;
  }

  [[nodiscard]] constexpr bool
  ends_with (string_view suffix) const noexcept
  {
    return m_size >= suffix.m_size
           && substr (m_size - suffix.m_size, suffix.m_size) == suffix;
  }

  [[nodiscard]] constexpr bool
  ends_with (char ch) const noexcept
  {
    return !empty () && back () == ch;
  }

  [[nodiscard]] constexpr size_type
  find (char ch, size_type pos = 0) const noexcept
  {
    for (size_type i = pos; i < m_size; ++i)
      {
        if (m_data[i] == ch)
          {
            return i;
          }
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find (string_view needle, size_type pos = 0) const noexcept
  {
    if (needle.empty ())
      {
        return pos <= m_size ? pos : npos;
      }
    if (pos > m_size || needle.m_size > m_size - pos)
      {
        return npos;
      }
    const size_type limit = m_size - needle.m_size;
    for (size_type i = pos; i <= limit; ++i)
      {
        if (substr (i, needle.m_size) == needle)
          {
            return i;
          }
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  rfind (char ch, size_type pos = npos) const noexcept
  {
    if (empty ())
      {
        return npos;
      }
    size_type i = pos < m_size ? pos : m_size - 1;
    while (true)
      {
        if (m_data[i] == ch)
          {
            return i;
          }
        if (i == 0)
          {
            break;
          }
        --i;
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  rfind (string_view needle, size_type pos = npos) const noexcept
  {
    if (needle.m_size > m_size)
      {
        return npos;
      }
    const size_type max_start = m_size - needle.m_size;
    size_type i = pos < max_start ? pos : max_start;
    if (needle.empty ())
      {
        return i;
      }
    while (true)
      {
        if (substr (i, needle.m_size) == needle)
          {
            return i;
          }
        if (i == 0)
          {
            break;
          }
        --i;
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find_first_of (string_view chars, size_type pos = 0) const noexcept
  {
    for (size_type i = pos; i < m_size; ++i)
      {
        if (chars.find (m_data[i]) != npos)
          {
            return i;
          }
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find_first_of (char ch, size_type pos = 0) const noexcept
  {
    return find (ch, pos);
  }

  [[nodiscard]] constexpr size_type
  find_last_of (string_view chars, size_type pos = npos) const noexcept
  {
    if (empty ())
      {
        return npos;
      }
    size_type i = pos < m_size ? pos : m_size - 1;
    while (true)
      {
        if (chars.find (m_data[i]) != npos)
          {
            return i;
          }
        if (i == 0)
          {
            break;
          }
        --i;
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find_last_of (char ch, size_type pos = npos) const noexcept
  {
    return rfind (ch, pos);
  }

  [[nodiscard]] constexpr size_type
  find_first_not_of (string_view chars, size_type pos = 0) const noexcept
  {
    for (size_type i = pos; i < m_size; ++i)
      {
        if (chars.find (m_data[i]) == npos)
          {
            return i;
          }
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find_first_not_of (char ch, size_type pos = 0) const noexcept
  {
    for (size_type i = pos; i < m_size; ++i)
      {
        if (m_data[i] != ch)
          {
            return i;
          }
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find_last_not_of (string_view chars, size_type pos = npos) const noexcept
  {
    if (empty ())
      {
        return npos;
      }
    size_type i = pos < m_size ? pos : m_size - 1;
    while (true)
      {
        if (chars.find (m_data[i]) == npos)
          {
            return i;
          }
        if (i == 0)
          {
            break;
          }
        --i;
      }
    return npos;
  }

  [[nodiscard]] constexpr size_type
  find_last_not_of (char ch, size_type pos = npos) const noexcept
  {
    if (empty ())
      {
        return npos;
      }
    size_type i = pos < m_size ? pos : m_size - 1;
    while (true)
      {
        if (m_data[i] != ch)
          {
            return i;
          }
        if (i == 0)
          {
            break;
          }
        --i;
      }
    return npos;
  }

  [[nodiscard]] constexpr bool
  contains (string_view needle) const noexcept
  {
    return find (needle) != npos;
  }

  [[nodiscard]] constexpr bool
  contains (char ch) const noexcept
  {
    return find (ch) != npos;
  }

  friend constexpr bool
  operator== (string_view lhs, string_view rhs) noexcept
  {
    return lhs.m_size == rhs.m_size && lhs.compare (rhs) == 0;
  }

  friend constexpr bool
  operator!= (string_view lhs, string_view rhs) noexcept
  {
    return !(lhs == rhs);
  }

  friend constexpr bool
  operator< (string_view lhs, string_view rhs) noexcept
  {
    return lhs.compare (rhs) < 0;
  }

  friend constexpr bool
  operator<= (string_view lhs, string_view rhs) noexcept
  {
    return lhs.compare (rhs) <= 0;
  }

  friend constexpr bool
  operator> (string_view lhs, string_view rhs) noexcept
  {
    return lhs.compare (rhs) > 0;
  }

  friend constexpr bool
  operator>= (string_view lhs, string_view rhs) noexcept
  {
    return lhs.compare (rhs) >= 0;
  }

private:
  static constexpr size_type
  cstr_len (const char *s) noexcept
  {
    size_type n = 0;
    while (s[n] != '\0')
      {
        ++n;
      }
    return n;
  }

  const char *m_data = nullptr;
  size_type m_size = 0;
};

inline namespace literals
{
inline namespace string_view_literals
{

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wuser-defined-literals"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wliteral-suffix"
#endif

[[nodiscard]] constexpr string_view
operator""sv (const char *str, size_t len) noexcept
{
  return string_view (str, len);
}

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

} // namespace string_view_literals
} // namespace literals

} // namespace ktl

using namespace ktl::literals::string_view_literals;

#endif // KTL_STRING_VIEW_H
