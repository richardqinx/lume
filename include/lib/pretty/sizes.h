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
 * Adapted from Fuchsia Zircon's pretty/sizes.h (BSD-style license).
 */
// Human-readable byte size formatting helpers.

#ifndef PRETTY_SIZES_H
#define PRETTY_SIZES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

// Buffer size (including trailing NUL) sufficient for any formatted size.
#define MAX_FORMAT_SIZE_LEN sizeof ("18446744073709551616B")

  // Formats |bytes| as a human-readable string (powers of 1024, units BKMGTPE).
  // If |unit| is 0, automatically chooses a unit with at most 4 whole digits.
  char *format_size_fixed (char *str, size_t str_size, size_t bytes,
                           char unit);

  // Equivalent to format_size_fixed (str, str_size, bytes, 0).
  char *format_size (char *str, size_t str_size, size_t bytes);

#ifdef __cplusplus
}
#endif

#endif // PRETTY_SIZES_H
