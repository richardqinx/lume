// SPDX-License-Identifier: MIT
// Copyright 2022 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIBC_MULTI_FILE_H
#define LIBC_MULTI_FILE_H

#ifdef __cplusplus

#include <ktl/array.h>
#include <ktl/string_view.h>
#include <libc/stdio.h>

// multi_file broadcasts write calls across multiple FILE* pointers. Null
// entries are ignored.  multi_file::write always returns `str.size ()`.
// Short writes and errors from underlying streams are deliberately ignored;
// the broadcast continues to the remaining streams.
template <size_t N> class multi_file : public FILE
{
public:
  using file_array = ktl::array<FILE *, N>;

  constexpr multi_file () noexcept : FILE{ this } {}

  constexpr explicit multi_file (const file_array &files) noexcept
      : FILE{ this }, m_files (files)
  {
  }

  constexpr multi_file (const multi_file &other) noexcept
      : multi_file (other.m_files)
  {
  }

  file_array &
  files () noexcept
  {
    return m_files;
  }

  const file_array &
  files () const noexcept
  {
    return m_files;
  }

  int
  write (ktl::string_view str)
  {
    for (FILE *file : m_files)
      {
        if (file != nullptr)
          {
            file->write (str);
          }
      }
    return static_cast<int> (str.size ());
  }

private:
  file_array m_files{};
};

template <size_t N>
multi_file (const ktl::array<FILE *, N> &) -> multi_file<N>;

#endif // __cplusplus

#endif // LIBC_MULTI_FILE_H
