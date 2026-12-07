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
 * Adapted from Fuchsia Zircon's explicit-memory/bytes.c (BSD-style license).
 */
// Implementation of non-elidable mandatory_memcpy and mandatory_memset.

#include <lib/explicit-memory/bytes.h>

void *
mandatory_memcpy (void *dst, const void *src, size_t n)
{
  auto *out = static_cast<volatile unsigned char *> (dst);
  const auto *in = static_cast<const volatile unsigned char *> (src);
  for (size_t i = 0; i < n; ++i)
    {
      out[i] = in[i];
    }
  return dst;
}

void *
mandatory_memset (void *dst, int c, size_t n)
{
  auto *out = static_cast<volatile unsigned char *> (dst);
  for (size_t i = 0; i < n; ++i)
    {
      out[i] = static_cast<unsigned char> (c);
    }
  return dst;
}
