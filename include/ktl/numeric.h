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
// Freestanding C++23 numeric operations for the Lume kernel.

#ifndef KTL_NUMERIC_H
#define KTL_NUMERIC_H

#include <ktl/utility.h>

namespace ktl
{

template <typename InputIterator, typename T>
constexpr T accumulate (InputIterator first, InputIterator last, T init)
{
  for (; first != last; ++first)
    init = ktl::move (init) + *first;
  return init;
}

template <typename InputIterator, typename T, typename BinaryOperation>
constexpr T accumulate (InputIterator first, InputIterator last, T init,
                        BinaryOperation operation)
{
  for (; first != last; ++first)
    init = operation (ktl::move (init), *first);
  return init;
}

template <typename InputIterator, typename T, typename BinaryOperation>
constexpr T reduce (InputIterator first, InputIterator last, T init,
                    BinaryOperation operation)
{
  for (; first != last; ++first)
    init = operation (ktl::move (init), *first);
  return init;
}

template <typename InputIterator, typename T>
constexpr T reduce (InputIterator first, InputIterator last, T init)
{
  return ktl::reduce (first, last, ktl::move (init),
                      [] (auto &&lhs, auto &&rhs) {
                        return ktl::forward<decltype (lhs)> (lhs)
                               + ktl::forward<decltype (rhs)> (rhs);
                      });
}

template <typename InputIterator>
constexpr auto reduce (InputIterator first, InputIterator last)
    -> remove_cvref_t<decltype (*first)>
{
  using value_type = remove_cvref_t<decltype (*first)>;
  return ktl::reduce (first, last, value_type{});
}

} // namespace ktl

#endif // KTL_NUMERIC_H
