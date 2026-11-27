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
// Freestanding C++23 <array> subset for the Lume kernel.

#ifndef KTL_ARRAY_H
#define KTL_ARRAY_H

#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <linux/types.h>

namespace ktl
{

template <typename T, size_t N>
struct array
{
  using value_type = T;
  using size_type = size_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;

  T elems[N];

  [[nodiscard]] constexpr reference
  operator[] (size_type pos) noexcept
  {
    return elems[pos];
  }

  [[nodiscard]] constexpr const_reference
  operator[] (size_type pos) const noexcept
  {
    return elems[pos];
  }

  [[nodiscard]] constexpr reference
  front () noexcept
  {
    return elems[0];
  }

  [[nodiscard]] constexpr const_reference
  front () const noexcept
  {
    return elems[0];
  }

  [[nodiscard]] constexpr reference
  back () noexcept
  {
    return elems[N - 1];
  }

  [[nodiscard]] constexpr const_reference
  back () const noexcept
  {
    return elems[N - 1];
  }

  [[nodiscard]] constexpr pointer
  data () noexcept
  {
    return elems;
  }

  [[nodiscard]] constexpr const_pointer
  data () const noexcept
  {
    return elems;
  }

  [[nodiscard]] constexpr iterator
  begin () noexcept
  {
    return elems;
  }

  [[nodiscard]] constexpr const_iterator
  begin () const noexcept
  {
    return elems;
  }

  [[nodiscard]] constexpr const_iterator
  cbegin () const noexcept
  {
    return elems;
  }

  [[nodiscard]] constexpr iterator
  end () noexcept
  {
    return elems + N;
  }

  [[nodiscard]] constexpr const_iterator
  end () const noexcept
  {
    return elems + N;
  }

  [[nodiscard]] constexpr const_iterator
  cend () const noexcept
  {
    return elems + N;
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return false;
  }

  [[nodiscard]] constexpr size_type
  size () const noexcept
  {
    return N;
  }

  [[nodiscard]] constexpr size_type
  max_size () const noexcept
  {
    return N;
  }

  constexpr void
  fill (const T &value)
  {
    for (size_type i = 0; i < N; ++i)
      {
        elems[i] = value;
      }
  }

  constexpr void
  swap (array &other) noexcept (noexcept (ktl::swap (elems[0], other.elems[0])))
  {
    for (size_type i = 0; i < N; ++i)
      {
        ktl::swap (elems[i], other.elems[i]);
      }
  }
};

template <typename T>
struct array<T, 0>
{
  using value_type = T;
  using size_type = size_t;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;

  [[nodiscard]] constexpr pointer
  data () noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr const_pointer
  data () const noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr iterator
  begin () noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr const_iterator
  begin () const noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr const_iterator
  cbegin () const noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr iterator
  end () noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr const_iterator
  end () const noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr const_iterator
  cend () const noexcept
  {
    return nullptr;
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return true;
  }

  [[nodiscard]] constexpr size_type
  size () const noexcept
  {
    return 0;
  }

  [[nodiscard]] constexpr size_type
  max_size () const noexcept
  {
    return 0;
  }

  constexpr void fill (const T &) noexcept {}
  constexpr void swap (array &) noexcept {}
};

template <typename T, typename... U>
array (T, U...) -> array<T, 1 + sizeof...(U)>;

template <typename T, size_t N>
[[nodiscard]] constexpr bool
operator== (const array<T, N> &lhs, const array<T, N> &rhs)
{
  for (size_t i = 0; i < N; ++i)
    {
      if (!(lhs[i] == rhs[i]))
        {
          return false;
        }
    }
  return true;
}

} // namespace ktl

#endif // KTL_ARRAY_H
