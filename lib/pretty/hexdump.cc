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
 * Adapted from Fuchsia Zircon's pretty/hexdump.cc (BSD-style license).
 */
// Hexadecimal + ASCII memory dump implementation.

#include <ctype.h>
#include <inttypes.h>
#include <kbl/align.h>
#include <ktl/algorithm.h>
#include <lib/pretty/hexdump.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void
hexdump_stdio_printf (void *printf_arg, const char *fmt, ...)
{
  va_list args;
  va_start (args, fmt);
  vfprintf (static_cast<FILE *> (printf_arg), fmt, args);
  va_end (args);
}

void
hexdump_very_ex (const void *ptr, size_t len, uint64_t disp_addr,
                 hexdump_printf_func_t *printf_func, void *printf_arg)
{
  const auto *bytes = static_cast<const uint8_t *> (ptr);

  for (size_t count = 0; count < len; count += 16)
    {
      union
      {
        uint32_t buf[4];
        uint8_t cbuf[16];
      } u{};
      size_t line_len = ktl::min<size_t> (len - count, 16);
      size_t word_count = kbl::div_round_up (line_len, size_t{ 4 });
      memcpy (u.cbuf, bytes + count, line_len);

      printf_func (printf_arg,
                   ((disp_addr + len) > 0xFFFFFFFFULL ? "0x%016" PRIx64 ": "
                                                      : "0x%08" PRIx64 ": "),
                   disp_addr + count);

      size_t i = 0;
      for (; i < word_count; ++i)
        {
          printf_func (printf_arg, "%08x ",
                       static_cast<unsigned int> (u.buf[i]));
        }
      for (; i < 4; ++i)
        {
          printf_func (printf_arg, "         ");
        }
      printf_func (printf_arg, "|");

      for (i = 0; i < 16; ++i)
        {
          unsigned char c = u.cbuf[i];
          if (i < line_len && isprint (c))
            {
              printf_func (printf_arg, "%c", static_cast<char> (c));
            }
          else
            {
              printf_func (printf_arg, ".");
            }
        }
      printf_func (printf_arg, "|\n");
    }
}

void
hexdump8_very_ex (const void *ptr, size_t len, uint64_t disp_addr,
                  hexdump_printf_func_t *printf_func, void *printf_arg)
{
  const auto *bytes = static_cast<const uint8_t *> (ptr);

  for (size_t count = 0; count < len; count += 16)
    {
      size_t line_len = ktl::min<size_t> (len - count, 16);

      printf_func (printf_arg,
                   ((disp_addr + len) > 0xFFFFFFFFULL ? "0x%016" PRIx64 ": "
                                                      : "0x%08" PRIx64 ": "),
                   disp_addr + count);

      size_t i = 0;
      for (; i < line_len; ++i)
        {
          printf_func (printf_arg, "%02hhx ", bytes[count + i]);
        }
      for (; i < 16; ++i)
        {
          printf_func (printf_arg, "   ");
        }
      printf_func (printf_arg, "|");

      for (i = 0; i < line_len; ++i)
        {
          unsigned char c = bytes[count + i];
          printf_func (printf_arg, "%c",
                       isprint (c) ? static_cast<char> (c) : '.');
        }
      printf_func (printf_arg, "\n");
    }
}

void
hexdump_ex (const void *ptr, size_t len, uint64_t disp_addr)
{
  hexdump_very_ex (ptr, len, disp_addr, hexdump_stdio_printf, stdout);
}

void
hexdump8_ex (const void *ptr, size_t len, uint64_t disp_addr)
{
  hexdump8_very_ex (ptr, len, disp_addr, hexdump_stdio_printf, stdout);
}
