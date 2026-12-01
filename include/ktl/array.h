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

#include <ktl/detail/verbose_abort.h>
#include <ktl/detail/reverse_iterator.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

template <typename T, size_t N>
struct array
{
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = detail::reverse_iterator<iterator>;
  using const_reverse_iterator = detail::reverse_iterator<const_iterator>;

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
  at (size_type pos) noexcept
  {
    if (pos >= N)
      {
        detail::__ktl_verbose_abort ("ktl::array::at: index out of bounds");
      }
    return elems[pos];
  }

  [[nodiscard]] constexpr const_reference
  at (size_type pos) const noexcept
  {
    if (pos >= N)
      {
        detail::__ktl_verbose_abort ("ktl::array::at: index out of bounds");
      }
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

  [[nodiscard]] constexpr reverse_iterator
  rbegin () noexcept
  {
    return reverse_iterator (end ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  rbegin () const noexcept
  {
    return const_reverse_iterator (end ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crbegin () const noexcept
  {
    return const_reverse_iterator (cend ());
  }

  [[nodiscard]] constexpr reverse_iterator
  rend () noexcept
  {
    return reverse_iterator (begin ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  rend () const noexcept
  {
    return const_reverse_iterator (begin ());
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crend () const noexcept
  {
    return const_reverse_iterator (cbegin ());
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
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = detail::reverse_iterator<iterator>;
  using const_reverse_iterator = detail::reverse_iterator<const_iterator>;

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

  [[nodiscard]] constexpr reference
  operator[] (size_type) noexcept
  {
    return *static_cast<pointer> (nullptr);
  }

  [[nodiscard]] constexpr const_reference
  operator[] (size_type) const noexcept
  {
    return *static_cast<const_pointer> (nullptr);
  }

  [[nodiscard]] constexpr reference
  at (size_type) noexcept
  {
    detail::__ktl_verbose_abort ("ktl::array<T, 0>::at: index out of bounds");
  }

  [[nodiscard]] constexpr const_reference
  at (size_type) const noexcept
  {
    detail::__ktl_verbose_abort ("ktl::array<T, 0>::at: index out of bounds");
  }

  [[nodiscard]] constexpr reference
  front () noexcept
  {
    return *static_cast<pointer> (nullptr);
  }

  [[nodiscard]] constexpr const_reference
  front () const noexcept
  {
    return *static_cast<const_pointer> (nullptr);
  }

  [[nodiscard]] constexpr reference
  back () noexcept
  {
    return *static_cast<pointer> (nullptr);
  }

  [[nodiscard]] constexpr const_reference
  back () const noexcept
  {
    return *static_cast<const_pointer> (nullptr);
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

  [[nodiscard]] constexpr reverse_iterator
  rbegin () noexcept
  {
    return reverse_iterator (nullptr);
  }

  [[nodiscard]] constexpr const_reverse_iterator
  rbegin () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crbegin () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }

  [[nodiscard]] constexpr reverse_iterator
  rend () noexcept
  {
    return reverse_iterator (nullptr);
  }

  [[nodiscard]] constexpr const_reverse_iterator
  rend () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }

  [[nodiscard]] constexpr const_reverse_iterator
  crend () const noexcept
  {
    return const_reverse_iterator (nullptr);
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

template <typename T, size_t N>
[[nodiscard]] constexpr bool
operator!= (const array<T, N> &lhs, const array<T, N> &rhs)
{
  return !(lhs == rhs);
}

template <typename T, size_t N>
[[nodiscard]] constexpr bool
operator< (const array<T, N> &lhs, const array<T, N> &rhs)
{
  for (size_t i = 0; i < N; ++i)
    {
      if (lhs[i] < rhs[i])
        {
          return true;
        }
      if (rhs[i] < lhs[i])
        {
          return false;
        }
    }
  return false;
}

template <typename T, size_t N>
[[nodiscard]] constexpr bool
operator<= (const array<T, N> &lhs, const array<T, N> &rhs)
{
  return !(rhs < lhs);
}

template <typename T, size_t N>
[[nodiscard]] constexpr bool
operator> (const array<T, N> &lhs, const array<T, N> &rhs)
{
  return rhs < lhs;
}

template <typename T, size_t N>
[[nodiscard]] constexpr bool
operator>= (const array<T, N> &lhs, const array<T, N> &rhs)
{
  return !(lhs < rhs);
}

template <size_t I, typename T, size_t N>
[[nodiscard]] constexpr T &
get (array<T, N> &arr) noexcept
{
  static_assert (I < N, "ktl::array index out of bounds");
  return arr.elems[I];
}

template <size_t I, typename T, size_t N>
[[nodiscard]] constexpr const T &
get (const array<T, N> &arr) noexcept
{
  static_assert (I < N, "ktl::array index out of bounds");
  return arr.elems[I];
}

template <size_t I, typename T, size_t N>
[[nodiscard]] constexpr T &&
get (array<T, N> &&arr) noexcept
{
  static_assert (I < N, "ktl::array index out of bounds");
  return ktl::move (arr.elems[I]);
}

template <size_t I, typename T, size_t N>
[[nodiscard]] constexpr const T &&
get (const array<T, N> &&arr) noexcept
{
  static_assert (I < N, "ktl::array index out of bounds");
  return ktl::move (arr.elems[I]);
}

namespace detail
{

template <typename T, size_t N, size_t... Is>
[[nodiscard]] constexpr array<remove_cv_t<T>, N>
to_array_copy_impl (T (&arr)[N], index_sequence<Is...>)
{
  return {{arr[Is]...}};
}

template <typename T, size_t N, size_t... Is>
[[nodiscard]] constexpr array<remove_cv_t<T>, N>
to_array_move_impl (T (&&arr)[N], index_sequence<Is...>)
{
  return {{ktl::move (arr[Is])...}};
}

} // namespace detail

template <typename T, size_t N>
[[nodiscard]] constexpr array<remove_cv_t<T>, N>
to_array (T (&arr)[N])
{
  static_assert (!is_array_v<T>, "ktl::to_array does not accept multi-dim");
  return detail::to_array_copy_impl (arr, make_index_sequence<N>{});
}

template <typename T, size_t N>
[[nodiscard]] constexpr array<remove_cv_t<T>, N>
to_array (T (&&arr)[N])
{
  static_assert (!is_array_v<T>, "ktl::to_array does not accept multi-dim");
  return detail::to_array_move_impl (ktl::move (arr),
                                     make_index_sequence<N>{});
}

template <typename T, size_t N>
struct tuple_size<array<T, N>> : integral_constant<size_t, N>
{
};

template <size_t I, typename T, size_t N>
struct tuple_element<I, array<T, N>>
{
  static_assert (I < N, "ktl::array index out of bounds");
  using type = T;
};

} // namespace ktl

namespace std
{

template <typename T, size_t N>
struct tuple_size<ktl::array<T, N>> : ktl::integral_constant<size_t, N>
{
};

template <size_t I, typename T, size_t N>
struct tuple_element<I, ktl::array<T, N>>
    : ktl::tuple_element<I, ktl::array<T, N>>
{
};

} // namespace std

#endif // KTL_ARRAY_H
