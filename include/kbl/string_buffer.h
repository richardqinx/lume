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

#ifndef KBL_STRING_BUFFER_H
#define KBL_STRING_BUFFER_H

#include <stdarg.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

#include <ktl/algorithm.h>
#include <ktl/string_view.h>
#include <lume/assert.h>

namespace kbl::internal
{

inline size_t
string_buffer_append_printf (char *dest, size_t remaining, const char *format,
                             va_list ap)
{
  if (remaining == 0U)
    {
      return 0U;
    }

  int count = vsnprintf (dest, remaining + 1U, format, ap);
  if (count < 0)
    {
      return 0U;
    }

  size_t length = static_cast<size_t> (count);
  return length >= remaining ? remaining : length;
}

} // namespace kbl::internal

namespace kbl
{

// A fixed-size buffer for assembling a string.
//
// kbl::string_buffer is designed to resemble a string except that it does not
// allocate heap storage.
//
// The buffer is sized to hold up to N characters plus a null-terminator.
template <size_t N> class string_buffer final
{
public:
  // Creates an empty string buffer.
  constexpr string_buffer () = default;

  // Creates a string buffer containing exactly one character and a null
  // terminator.  This constructor is constinit in practice so that it can be
  // used for a path element without generating a dynamic initializer.
  constexpr explicit string_buffer (char c) : m_length (1), m_data{ c, '\0' }
  {
    static_assert (N >= 1);
  }

  // Releases the string buffer.
  ~string_buffer () = default;

  // Returns a pointer to the null-terminated contents of the string.
  char *
  data ()
  {
    return m_data;
  }

  const char *
  data () const
  {
    return m_data;
  }

  const char *
  c_str () const
  {
    return m_data;
  }

  // Returns the length of the string, excluding its null terminator.
  size_t
  length () const
  {
    return m_length;
  }

  size_t
  size () const
  {
    return m_length;
  }

  // Returns true when the string contains no characters before its terminator.
  bool
  empty () const
  {
    return m_length == 0U;
  }

  // Returns the capacity of the buffer.
  constexpr size_t
  capacity () const
  {
    return N;
  }

  // Character iterators, excluding the null terminator.
  char *
  begin ()
  {
    return data ();
  }

  const char *
  begin () const
  {
    return data ();
  }

  const char *
  cbegin () const
  {
    return data ();
  }

  char *
  end ()
  {
    return data () + length ();
  }

  const char *
  end () const
  {
    return data () + length ();
  }

  const char *
  cend () const
  {
    return data () + length ();
  }

  // Gets a reference to the character at the specified index.
  // Position must be in the range [0, length()].
  char &
  operator[] (size_t pos)
  {
    return m_data[pos];
  }

  const char &
  operator[] (size_t pos) const
  {
    return m_data[pos];
  }

  // Clears the string buffer.
  void
  clear ()
  {
    m_length = 0U;
    m_data[0] = 0;
  }

  // Clears existing data from the buffer and sets the buffer to the new value,
  // plus a null terminator.
  // The view's length must not exceed N; exactly N characters still leave
  // space for the separate trailing terminator.
  void
  set (ktl::string_view data)
  {
    LX_DEBUG_ASSERT (data.size () <= N);
    m_length = data.length ();
    memcpy (m_data, data.data (), data.length ());
    m_data[m_length] = '\0';
  }

  // Resizes the string buffer.
  // If the current length is less than |count|, additional characters are
  // appended with the value |ch|.
  // If the current length is greater than |count|, the string is truncated.
  // |count| must be less than or equal to |N|.
  void
  resize (size_t count, char ch = '\0')
  {
    LX_DEBUG_ASSERT (count <= N);
    if (m_length < count)
      {
        memset (m_data + m_length, ch, count - m_length);
      }
    m_length = count;
    m_data[m_length] = 0;
  }

  // Remove the first |count| characters from the string buffer.
  // count must not exceed the current length, rather than merely capacity.
  void
  remove_prefix (size_t count)
  {
    LX_DEBUG_ASSERT (count <= m_length);
    m_length -= count;
    memmove (m_data, m_data + count, m_length);
    m_data[m_length] = '\0';
  }

  // Appends a single character.
  // The result is truncated if the appended content does not fit completely.
  string_buffer &
  append (char ch)
  {
    if (m_length < N)
      {
        m_data[m_length++] = ch;
        m_data[m_length] = 0;
      }
    return *this;
  }

  // Appends content to the string buffer from a null-terminated C string.
  // The result is truncated if the appended content does not fit completely.
  // |data| must not be null.
  string_buffer &
  append (const char *data)
  {
    append (data, ktl::string_view (data).size ());
    return *this;
  }

  // Appends content to the string buffer from a character array of given
  // length.  The result is truncated if the appended content does not fit
  // completely.  |data| must not be null.
  string_buffer &
  append (const char *data, size_t length)
  {
    append_internal (data, length);
    return *this;
  }

  // Appends content to the string buffer from a string view.
  // The result is truncated if the appended content does not fit completely.
  string_buffer &
  append (ktl::string_view view)
  {
    append_internal (view.data (), view.length ());
    return *this;
  }

  // Appends |printf()|-like input.
  // The result is truncated if the appended content does not fit completely.
  string_buffer &
  append_printf (const char *format, ...)
      __attribute__ ((__format__ (__printf__, 2, 3)))
  {
    va_list ap;
    va_start (ap, format);
    append_vprintf (format, ap);
    va_end (ap);
    return *this;
  }

  // Appends |vprintf()|-like input using a |va_list|.
  // The result is truncated if the appended content does not fit completely.
  string_buffer &
  append_vprintf (const char *format, va_list ap)
  {
    m_length += internal::string_buffer_append_printf (
        m_data + m_length, N - m_length, format, ap);
    return *this;
  }

  // Creates a string view backed by the string.
  // The string view does not take ownership of the data so the string
  // must outlast the string view.
  operator ktl::string_view () const
  {
    return ktl::string_view (data (), length ());
  }

private:
  void
  append_internal (const char *data, size_t length)
  {
    size_t remaining = N - m_length;
    length = ktl::min (length, remaining);
    memcpy (m_data + m_length, data, length);
    m_length += length;
    m_data[m_length] = 0;
  }

  size_t m_length = 0U;
  char m_data[N + 1U] = { 0 };
};

} // namespace kbl

#endif // KBL_STRING_BUFFER_H
