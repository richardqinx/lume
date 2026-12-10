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
 * Adapted from Fuchsia Zircon's lib/uart/parse.h (BSD-style license).
 */
// Comma-separated integer parser/formatter for UART boot configuration
// strings.

#ifndef LIB_UART_PARSE_H
#define LIB_UART_PARSE_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/string_view.h>
#include <ktl/type_traits.h>
#include <stdio.h>
#include <stdlib.h>

namespace uart::internal
{

// parse_config a comma-separated list of integers of the form
// `,1,2,3,...,1000`, where the list must begin with a comma.
//
// Input integers may be decimal (42), hexadecimal (0x2a) or octal (052).
//
// Returns the number of elements parsed from the string.
template <typename... Uint>
size_t
parse_ints (ktl::string_view str, Uint *...args)
{
  auto next = [&] (auto *arg) -> size_t
    {
      if (str.size () < 2 || str.front () != ',')
        {
          str.remove_prefix (str.size ());
          return 0;
        }
      str.remove_prefix (1);

      // parse_config the leading sign and 0x (hex) or 0 (octal) indicator. Note
      // that strtoul would do this with base=0, but doing it ahead of time
      // allows us to trim leading zeros from the string so that we can always
      // use a small buffer for the NUL-terminated copy of the digits to parse.
      bool negative = false;
      if ((str[0] == '-' || str[0] == '+') && str.size () > 1)
        {
          negative = (str[0] == '-');
          str.remove_prefix (1);
        }

      int base = 10;
      if (str[0] == '0' && str.size () > 1)
        {
          if (str[1] == 'x' || str[1] == 'X')
            {
              base = 16;
              str.remove_prefix (2);
            }
          else
            {
              base = 8;
            }
          while (str.size () > 1 && str[0] == '0')
            {
              str.remove_prefix (1);
            }
        }

      size_t end = str.find_first_not_of ("0123456789abcdefABCDEF");
      if (end == ktl::string_view::npos)
        {
          end = str.size ();
        }
      if (end == 0)
        {
          // The comma was followed by a non-numerical character.
          return 0;
        }

      // Since leading zeros were removed, any string of digits that doesn't fit
      // in this buffer would be an integer that overflows the type anyway.
      ktl::array<char, 32> buf{};
      if (end < buf.size ())
        {
          buf[str.substr (0, end).copy (buf.data (), buf.size () - 1)] = '\0';
          str.remove_prefix (end);
          char *p = nullptr;
          uint64_t value = strtoul (buf.data (), &p, base);
          if (p == &buf[end])
            {
              if (negative)
                {
                  value = -value;
                }
              *arg = static_cast<ktl::decay_t<decltype (*arg)>> (value);
              return 1;
            }
        }
      return 0;
    };
  return (next (args) + ... + 0);
}

template <typename... Uint>
inline void
unparse_ints (FILE *out, Uint... args)
{
  (fprintf (out, ",%#lx", static_cast<unsigned long> (args)), ...);
}

} // namespace uart::internal

#endif // LIB_UART_PARSE_H
