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

#include <linux/types.h>

namespace ktl
{

class string_view
{
public:
  using value_type = char;
  using size_type = size_t;
  using const_pointer = const char *;
  using const_reference = const char &;
  using const_iterator = const char *;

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
  end () const noexcept
  {
    return m_data + m_size;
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

  constexpr size_type
  copy (char *dest, size_type count, size_type pos = 0) const noexcept
  {
    if (pos >= m_size)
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
    if (pos >= m_size)
      {
        return string_view ();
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
  operator< (string_view lhs, string_view rhs) noexcept
  {
    return lhs.compare (rhs) < 0;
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

} // namespace ktl

#endif // KTL_STRING_VIEW_H
