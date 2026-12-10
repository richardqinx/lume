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
 * Adapted from Fuchsia Zircon's pretty/cpp/sizes.h (BSD-style license).
 */
// C++ wrapper for formatting and parsing human-readable byte sizes.

#ifndef PRETTY_CPP_SIZES_H
#define PRETTY_CPP_SIZES_H

#include <ktl/algorithm.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <lib/pretty/sizes.h>
#include <stddef.h>
#include <stdint.h>

namespace pretty
{

// Units for formatting byte sizes.
enum class size_unit : char
{
  AUTO = 0,
  BYTES = 'B',
  KIB = 'K',
  MIB = 'M',
  GIB = 'G',
  TIB = 'T',
  PIB = 'P',
  EIB = 'E',
};

// Inline stack buffer holding a formatted human-readable byte size string.
//
// Example:
//   printf ("Free memory: %s\n", pretty::formatted_bytes (bytes).c_str ());
//
// See `format_size` and `format_size_fixed` in <lib/pretty/sizes.h> for
// details.
class formatted_bytes
{
public:
  // Unit suffix, or the empty string for size_unit::AUTO.
  [[nodiscard]] static ktl::string_view to_string (size_unit unit) noexcept;

  // Construct an empty string.
  formatted_bytes () noexcept { m_buff[0] = '\0'; }

  // Construct a string representing the given size.
  //
  // Chooses an appropriate unit ('k', 'M', etc) based on the size.
  explicit formatted_bytes (size_t size) noexcept { set_size (size); }

  // Construct a string representing the given size, using the given units.
  formatted_bytes (size_t size, size_unit unit) noexcept
  {
    set_size (size, unit);
  }

  // default copy operators.
  formatted_bytes (const formatted_bytes &) = default;
  formatted_bytes &operator= (const formatted_bytes &) = default;

  // Update the string to the given size.
  formatted_bytes &
  set_size (size_t size) noexcept
  {
    format_size (m_buff, sizeof (m_buff), size);
    return *this;
  }

  formatted_bytes &
  set_size (size_t size, size_unit unit) noexcept
  {
    format_size_fixed (m_buff, sizeof (m_buff), size,
                       static_cast<char> (unit));
    return *this;
  }

  // Borrow the formatted string; invalidated by mutation or destruction.
  [[nodiscard]] ktl::string_view
  str () const noexcept
  {
    return m_buff;
  }

  // Borrow the NUL-terminated string for C interfaces such as printf.
  [[nodiscard]] const char *
  c_str () const noexcept
  {
    return m_buff;
  }

  // Formatted magnitude without the unit suffix.
  [[nodiscard]] ktl::string_view
  magnitude () const noexcept
  {
    auto sv = str ();
    sv.remove_suffix (ktl::min<size_t> (1, sv.size ()));
    return sv;
  }

  // Associated suffix unit, or AUTO for an empty string.
  [[nodiscard]] size_unit
  unit () const noexcept
  {
    auto sv = str ();
    return sv.empty () ? size_unit::AUTO : static_cast<size_unit> (sv.back ());
  }

private:
  // The formatted string.
  char m_buff[MAX_FORMAT_SIZE_LEN];
};

// Reverse of format_size (): parses strings like "123.4K" or "123" (implicit
// B). Return ktl::nullopt for malformed input, overflow, or a value that does
// not resolve to an integral number of bytes after applying the unit scale.
[[nodiscard]] ktl::optional<uint64_t>
parse_size_bytes (ktl::string_view formatted_bytes) noexcept;

} // namespace pretty

#endif // PRETTY_CPP_SIZES_H
