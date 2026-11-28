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
// Freestanding C++23 <new> subset for the Lume kernel.

#ifndef KTL_NEW_H
#define KTL_NEW_H

#include <linux/types.h>

namespace ktl
{

enum class align_val_t : size_t
{
};

struct destroying_delete_t
{
  explicit destroying_delete_t () = default;
};

inline constexpr destroying_delete_t destroying_delete{};

struct nothrow_t
{
  explicit nothrow_t () = default;
};

inline constexpr nothrow_t nothrow{};

template <typename T>
[[nodiscard]] constexpr T *launder (T *pointer) noexcept
{
  return __builtin_launder (pointer);
}

} // namespace ktl

#endif // KTL_NEW_H
