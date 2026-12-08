// SPDX-License-Identifier: MIT
// Copyright 2021 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#include <libc/string-file.h>

#include <ktl/string_view.h>

int
string_file::write (ktl::string_view str)
{
  // Last element is reserved for the NUL terminator.
  if (!m_buffer.empty ())
    {
      m_offset += str.copy (m_buffer.data () + m_offset,
                            m_buffer.size () - m_offset - 1);
    }
  return static_cast<int> (str.size ());
}

ktl::span<char>
string_file::take () &&
{
  if (!m_buffer.empty ())
    {
      m_buffer[m_offset] = '\0';
      return m_buffer.subspan (0, m_offset + 1);
    }
  return {};
}
