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
 * Adapted from Fuchsia Zircon's pretty/hexdump.h (BSD-style license).
 */
// Hexadecimal + ASCII memory dump helpers.

#ifndef PRETTY_HEXDUMP_H
#define PRETTY_HEXDUMP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

  typedef void hexdump_printf_func_t (void *arg, const char *fmt, ...)
      __attribute__ ((__format__ (__printf__, 2, 3)));

  // A wrapper on vfprintf passable as hexdump_printf_func_t.
  void hexdump_stdio_printf (void *arg, const char *fmt, ...)
      __attribute__ ((__format__ (__printf__, 2, 3)));

  // Dump memory 32 bits or 8 bits at a time through a custom printf callback.
  void hexdump_very_ex (const void *ptr, size_t len, uint64_t disp_addr,
                        hexdump_printf_func_t *printf_func, void *printf_arg);
  void hexdump8_very_ex (const void *ptr, size_t len, uint64_t disp_addr,
                         hexdump_printf_func_t *printf_func, void *printf_arg);

  // Same as the *_very_ex variants, writing to stdout.
  void hexdump_ex (const void *ptr, size_t len, uint64_t disp_addr);
  void hexdump8_ex (const void *ptr, size_t len, uint64_t disp_addr);

  static inline void
  hexdump (const void *ptr, size_t len)
  {
    hexdump_ex (ptr, len, (uint64_t)((uintptr_t)ptr));
  }

  static inline void
  hexdump8 (const void *ptr, size_t len)
  {
    hexdump8_ex (ptr, len, (uint64_t)((uintptr_t)ptr));
  }

#ifdef __cplusplus
}
#endif

#endif // PRETTY_HEXDUMP_H
