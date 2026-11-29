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
// Freestanding C++23 <utility> subset for the Lume kernel.

#ifndef KTL_UTILITY_H
#define KTL_UTILITY_H

#include <ktl/forward.h>
#include <ktl/type_traits.h>
#include <linux/types.h>

#if !defined(_GLIBCXX_MOVE_H) && !defined(_LIBCPP___UTILITY_MOVE_H)
namespace std
{

template <typename T>
[[nodiscard]] constexpr ktl::remove_reference_t<T> &&
move (T &&t) noexcept
{
  return static_cast<ktl::remove_reference_t<T> &&> (t);
}

} // namespace std
#endif

namespace ktl
{

using std::move;

template <typename T, typename U = T>
constexpr T
exchange (T &obj, U &&new_value) noexcept (
    is_nothrow_move_constructible_v<T> && is_nothrow_assignable_v<T &, U>)
{
  T old_value = move (obj);
  obj = forward<U> (new_value);
  return old_value;
}

template <typename T>
constexpr enable_if_t<is_move_constructible_v<T> && is_move_assignable_v<T>>
swap (T &a, T &b) noexcept (is_nothrow_move_constructible_v<T>
                            && is_nothrow_move_assignable_v<T>)
{
  T tmp = move (a);
  a = move (b);
  b = move (tmp);
}

template <typename T, size_t N>
constexpr void
swap (T (&a)[N], T (&b)[N]) noexcept (noexcept (swap (*a, *b)))
{
  for (size_t i = 0; i < N; ++i)
    {
      swap (a[i], b[i]);
    }
}

template <typename Enum>
[[nodiscard]] constexpr underlying_type_t<Enum>
to_underlying (Enum e) noexcept
{
  return static_cast<underlying_type_t<Enum>> (e);
}

// In-place construction tags.

struct in_place_t
{
  explicit in_place_t () = default;
};
inline constexpr in_place_t in_place{};

template <typename T>
struct in_place_type_t
{
  explicit in_place_type_t () = default;
};
template <typename T>
inline constexpr in_place_type_t<T> in_place_type{};

template <size_t I>
struct in_place_index_t
{
  explicit in_place_index_t () = default;
};
template <size_t I>
inline constexpr in_place_index_t<I> in_place_index{};

// Compile-time integer sequences.

template <typename T, T... Ints>
struct integer_sequence
{
  static_assert (is_integral_v<T>, "integer_sequence requires integral type");
  using value_type = T;
  static constexpr size_t
  size () noexcept
  {
    return sizeof...(Ints);
  }
};

template <size_t... Ints>
using index_sequence = integer_sequence<size_t, Ints...>;

#if defined(__clang__)
template <typename T, T N>
using make_integer_sequence = __make_integer_seq<integer_sequence, T, N>;
#else
template <typename T, T N>
using make_integer_sequence = integer_sequence<T, __integer_pack (N)...>;
#endif

template <size_t N>
using make_index_sequence = make_integer_sequence<size_t, N>;

template <typename... T>
using index_sequence_for = make_index_sequence<sizeof...(T)>;

// Pair.

template <typename T1, typename T2>
struct pair
{
  using first_type = T1;
  using second_type = T2;

  T1 first;
  T2 second;

  constexpr pair () = default;

  constexpr pair (const T1 &x, const T2 &y) : first (x), second (y) {}

  template <typename U1, typename U2>
  constexpr pair (U1 &&x, U2 &&y)
      : first (forward<U1> (x)), second (forward<U2> (y))
  {
  }

  constexpr bool
  operator== (const pair &other) const
  {
    return first == other.first && second == other.second;
  }
};

template <typename T1, typename T2>
pair (T1, T2) -> pair<T1, T2>;

template <typename T1, typename T2>
[[nodiscard]] constexpr pair<decay_t<T1>, decay_t<T2>>
make_pair (T1 &&x, T2 &&y)
{
  return pair<decay_t<T1>, decay_t<T2>> (forward<T1> (x), forward<T2> (y));
}

template <size_t I, typename T1, typename T2>
[[nodiscard]] constexpr auto &
get (pair<T1, T2> &p) noexcept
{
  static_assert (I < 2, "pair index out of range");
  if constexpr (I == 0)
    {
      return p.first;
    }
  else
    {
      return p.second;
    }
}

template <size_t I, typename T1, typename T2>
[[nodiscard]] constexpr const auto &
get (const pair<T1, T2> &p) noexcept
{
  static_assert (I < 2, "pair index out of range");
  if constexpr (I == 0)
    {
      return p.first;
    }
  else
    {
      return p.second;
    }
}

template <size_t I, typename T1, typename T2>
[[nodiscard]] constexpr auto &&
get (pair<T1, T2> &&p) noexcept
{
  static_assert (I < 2, "pair index out of range");
  if constexpr (I == 0)
    {
      return forward<T1> (p.first);
    }
  else
    {
      return forward<T2> (p.second);
    }
}

namespace detail
{

struct ignore_t
{
  template <typename T>
  constexpr const ignore_t &
  operator= (const T &) const noexcept
  {
    return *this;
  }
};

} // namespace detail

inline constexpr detail::ignore_t ignore{};

template <typename T>
struct tuple_size;

template <typename T>
struct tuple_size<const T> : tuple_size<T>
{
};

template <typename T>
struct tuple_size<volatile T> : tuple_size<T>
{
};

template <typename T>
struct tuple_size<const volatile T> : tuple_size<T>
{
};

template <typename T>
inline constexpr size_t tuple_size_v = tuple_size<T>::value;

template <size_t I, typename T>
struct tuple_element;

template <size_t I, typename T>
struct tuple_element<I, const T>
{
  using type = const typename tuple_element<I, T>::type;
};

template <size_t I, typename T>
struct tuple_element<I, volatile T>
{
  using type = volatile typename tuple_element<I, T>::type;
};

template <size_t I, typename T>
struct tuple_element<I, const volatile T>
{
  using type = const volatile typename tuple_element<I, T>::type;
};

template <size_t I, typename T>
using tuple_element_t = typename tuple_element<I, T>::type;

template <typename T1, typename T2>
struct tuple_size<pair<T1, T2>> : integral_constant<size_t, 2>
{
};

template <typename T1, typename T2>
struct tuple_element<0, pair<T1, T2>>
{
  using type = T1;
};

template <typename T1, typename T2>
struct tuple_element<1, pair<T1, T2>>
{
  using type = T2;
};

} // namespace ktl

namespace std
{

template <typename T>
struct tuple_size;

template <size_t I, typename T>
struct tuple_element;

template <typename T1, typename T2>
struct tuple_size<ktl::pair<T1, T2>>
    : ktl::integral_constant<size_t, 2>
{
};

template <size_t I, typename T1, typename T2>
struct tuple_element<I, ktl::pair<T1, T2>>
    : ktl::tuple_element<I, ktl::pair<T1, T2>>
{
};

} // namespace std

#endif // KTL_UTILITY_H
