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

  // Formats |bytes| as a human-readable string like "123.4k". Units are in
  // powers of 1024, so "k" is technically "kiB", etc. Values smaller than "k"
  // have the suffix "B".
  //
  // Exact multiples of a unit are displayed without a decimal;
  // e.g., "17k" means the value is exactly 17 * 1024.
  //
  // Otherwise, a decimal is present; e.g., "17.0k" means the value
  // is (17 * 1024) +/- epsilon.
  //
  // |str_size| is the size of the memory pointed to by |str|,
  // including the trailing NUL.
  //
  // |unit| is the unit to use, one of [BkMGTPE]. If zero, picks a natural
  // unit for the size, ensuring at most four whole decimal places. If
  // |unit| is unknown, the output will have a '?' prefix but otherwise
  // behave the same as |unit==0|.
  //
  // Returns |str|.
  char *format_size_fixed (char *str, size_t str_size, size_t bytes,
                           char unit);

  // Calls format_size_fixed() with unit=0, picking a natural unit for the size.
  char *format_size (char *str, size_t str_size, size_t bytes);

#ifdef __cplusplus
}
#endif

#endif // PRETTY_SIZES_H
