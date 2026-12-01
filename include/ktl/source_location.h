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
// Freestanding C++23 <source_location> subset for the Lume kernel.

#ifndef KTL_SOURCE_LOCATION_H
#define KTL_SOURCE_LOCATION_H

#include <stdint.h>

namespace ktl
{

class source_location
{
public:
  using line_type = uint32_t;
  using column_type = uint32_t;

#if defined(__has_builtin) && __has_builtin(__builtin_COLUMN)
#define KTL_DEFAULT_COLUMN __builtin_COLUMN ()
#else
#define KTL_DEFAULT_COLUMN 0U
#endif

  static consteval source_location
  current (const char *file = __builtin_FILE (),
           line_type line = __builtin_LINE (),
           const char *function = __builtin_FUNCTION (),
           column_type column = KTL_DEFAULT_COLUMN) noexcept
  {
    return source_location (file, line, function, column);
  }

#undef KTL_DEFAULT_COLUMN

  constexpr const char *file_name () const noexcept { return file_; }
  constexpr line_type line () const noexcept { return line_; }
  constexpr const char *function_name () const noexcept { return function_; }
  constexpr column_type column () const noexcept { return column_; }

private:
  constexpr source_location (const char *file, line_type line,
                             const char *function, column_type column) noexcept
      : file_ (file), line_ (line), function_ (function), column_ (column)
  {
  }

  const char *file_;
  line_type line_;
  const char *function_;
  column_type column_;
};

} // namespace ktl

#endif // KTL_SOURCE_LOCATION_H
