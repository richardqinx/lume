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
// Freestanding C++23 <forward> subset for the Lume kernel.

#ifndef KTL_FORWARD_H
#define KTL_FORWARD_H

#include <ktl/type_traits.h>

#if !defined(_GLIBCXX_MOVE_H) && !defined(_LIBCPP___UTILITY_FORWARD_H)
namespace std
{

template <typename T>
[[nodiscard]] constexpr T &&
forward (ktl::remove_reference_t<T> &t) noexcept
{
  return static_cast<T &&> (t);
}

template <typename T>
[[nodiscard]] constexpr T &&
forward (ktl::remove_reference_t<T> &&t) noexcept
{
  static_assert (!ktl::is_lvalue_reference_v<T>,
                 "cannot forward an rvalue as an lvalue");
  return static_cast<T &&> (t);
}

} // namespace std
#endif

namespace ktl
{

using std::forward;

} // namespace ktl

#endif // KTL_FORWARD_H
