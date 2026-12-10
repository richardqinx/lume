// SPDX-License-Identifier: MIT
// Copyright 2021 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIBC_STRING_FILE_H
#define LIBC_STRING_FILE_H

#ifdef __cplusplus
#include <ktl/algorithm.h>
#include <ktl/span.h>
#include <ktl/string_view.h>
#include <libc/stdio.h>

// FILE* wrapper over a fixed-size character buffer.
class string_file : public FILE
{
public:
  string_file () = delete;
  string_file (const string_file &) = delete;
  string_file &operator= (const string_file &) = delete;

  explicit string_file (ktl::span<char> s) noexcept : FILE (this), m_buffer (s)
  {
  }

  ~string_file () = default;

  // Adds a NUL terminator at the end of the current buffer and returns a view
  // into the written section (including the NUL terminator).
  ktl::span<char> take () &&;

  // Returns `str.size ()` and writes as much of `str` as fits in the buffer
  // `[m_offset, size - 1)` while reserving the last byte for NUL.
  int write (ktl::string_view str);

  // Borrow the already written portion, excluding the reserved terminator.
  [[nodiscard]] ktl::span<char>
  used_region () const noexcept
  {
    return (m_offset > 0) ? ktl::span<char>{ m_buffer.data (), m_offset }
                          : ktl::span<char>{};
  }

  // Borrow unused storage, excluding the last byte reserved for NUL.
  [[nodiscard]] ktl::span<char>
  available_region () const noexcept
  {
    const size_t available
        = ktl::max<size_t> (m_buffer.size () - m_offset, 1) - 1;
    return (available > 0)
               ? ktl::span<char>{ m_buffer.data () + m_offset, available }
               : ktl::span<char>{};
  }

  // Advance as if up to amt bytes had been written, without changing bytes.
  // Useful after a producer writes directly into available_region().
  void
  skip (size_t amt) noexcept
  {
    m_offset += ktl::min (amt, available_region ().size ());
  }

  // Borrow the written bytes as a string; no NUL terminator is required or
  // added. The backing buffer remains owned by the caller. Both forms below
  // produce the same view of a string_file s:
  //   s.as_string_view ();
  //   static_cast<ktl::string_view> (s);
  [[nodiscard]] ktl::string_view
  as_string_view () const noexcept
  {
    return (m_offset > 0) ? ktl::string_view{ m_buffer.data (), m_offset }
                          : ktl::string_view{};
  }

  explicit
  operator ktl::string_view () const noexcept
  {
    return as_string_view ();
  }

private:
  ktl::span<char> m_buffer;
  size_t m_offset = 0;
};

#endif // __cplusplus

#endif // LIBC_STRING_FILE_H
