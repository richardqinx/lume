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
 * Adapted from Fuchsia Zircon's lib/affine/utils.h (BSD-style license).
 */
// Saturating int64_t addition and subtraction helpers for affine transforms.

#ifndef AFFINE_UTILS_H
#define AFFINE_UTILS_H

#include <ktl/limits.h>
#include <stdint.h>

namespace affine
{
namespace utils
{

[[nodiscard]] inline int64_t
clamp_add (int64_t a, int64_t b) noexcept
{
  int64_t ret = 0;
  if (__builtin_add_overflow (a, b, &ret)) [[unlikely]]
    {
      return (b < 0) ? ktl::numeric_limits<int64_t>::min ()
                     : ktl::numeric_limits<int64_t>::max ();
    }
  return ret;
}

[[nodiscard]] inline int64_t
clamp_sub (int64_t a, int64_t b) noexcept
{
  int64_t ret = 0;
  if (__builtin_sub_overflow (a, b, &ret)) [[unlikely]]
    {
      return (b < 0) ? ktl::numeric_limits<int64_t>::max ()
                     : ktl::numeric_limits<int64_t>::min ();
    }
  return ret;
}

} // namespace utils
} // namespace affine

#endif // AFFINE_UTILS_H
