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
// Freestanding C++23 <initializer_list> subset for the Lume kernel.

#ifndef KTL_INITIALIZER_LIST_H
#define KTL_INITIALIZER_LIST_H

#include <linux/types.h>

namespace std
{

template <typename T>
class initializer_list
{
public:
  using value_type = T;
  using reference = const T &;
  using const_reference = const T &;
  using size_type = size_t;
  using iterator = const T *;
  using const_iterator = const T *;

  constexpr initializer_list () noexcept : first_ (nullptr), size_ (0) {}

  [[nodiscard]] constexpr size_type
  size () const noexcept
  {
    return size_;
  }

  [[nodiscard]] constexpr const_iterator
  begin () const noexcept
  {
    return first_;
  }

  [[nodiscard]] constexpr const_iterator
  end () const noexcept
  {
    return first_ + size_;
  }

private:
  constexpr initializer_list (const_iterator first, size_type size) noexcept
      : first_ (first), size_ (size)
  {
  }

  const_iterator first_;
  size_type size_;
};

template <typename T>
[[nodiscard]] constexpr const T *
begin (initializer_list<T> values) noexcept
{
  return values.begin ();
}

template <typename T>
[[nodiscard]] constexpr const T *
end (initializer_list<T> values) noexcept
{
  return values.end ();
}

} // namespace std

namespace ktl
{

using std::initializer_list;

} // namespace ktl

#endif // KTL_INITIALIZER_LIST_H
