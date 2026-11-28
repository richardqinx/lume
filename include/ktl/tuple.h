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
// Freestanding C++23 <tuple> subset for the Lume kernel.

#ifndef KTL_TUPLE_H
#define KTL_TUPLE_H

#include <ktl/functional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <linux/types.h>

namespace ktl
{

template <typename... Types>
class tuple;

namespace detail
{

template <size_t I, typename T>
struct tuple_leaf
{
  [[no_unique_address]] T value;

  constexpr tuple_leaf ()
    requires (is_default_constructible_v<T>)
      : value ()
  {
  }

  template <typename U>
    requires (!is_same_v<remove_cvref_t<U>, tuple_leaf>
              && is_constructible_v<T, U>)
  constexpr explicit tuple_leaf (U &&v) noexcept (
      is_nothrow_constructible_v<T, U>)
      : value (ktl::forward<U> (v))
  {
  }

  constexpr tuple_leaf (const tuple_leaf &) = default;
  constexpr tuple_leaf (tuple_leaf &&) = default;
  constexpr tuple_leaf &operator= (const tuple_leaf &) = default;
  constexpr tuple_leaf &operator= (tuple_leaf &&) = default;
};

template <size_t I, typename T>
struct tuple_leaf<I, T &>
{
  T &value;

  constexpr explicit tuple_leaf (T &v) noexcept : value (v) {}

  constexpr tuple_leaf (const tuple_leaf &) noexcept = default;
  constexpr tuple_leaf (tuple_leaf &&) noexcept = default;

  constexpr tuple_leaf &
  operator= (const tuple_leaf &other)
  {
    value = other.value;
    return *this;
  }

  template <typename U>
  constexpr tuple_leaf &
  operator= (U &&other)
  {
    value = ktl::forward<U> (other);
    return *this;
  }
};

template <size_t I, typename T>
struct tuple_leaf<I, T &&>
{
  T &&value;

  constexpr explicit tuple_leaf (T &&v) noexcept : value (ktl::move (v)) {}
  constexpr tuple_leaf (const tuple_leaf &) = delete;
  constexpr tuple_leaf (tuple_leaf &&other) noexcept
      : value (ktl::move (other.value))
  {
  }
};

template <size_t I, typename... Types>
struct nth_type;

template <typename Head, typename... Tail>
struct nth_type<0, Head, Tail...>
{
  using type = Head;
};

template <size_t I, typename Head, typename... Tail>
struct nth_type<I, Head, Tail...> : nth_type<I - 1, Tail...>
{
};

template <size_t I, typename... Types>
using nth_type_t = typename nth_type<I, Types...>::type;

template <typename Target, typename... Types>
struct type_count;

template <typename Target>
struct type_count<Target> : integral_constant<size_t, 0>
{
};

template <typename Target, typename Head, typename... Tail>
struct type_count<Target, Head, Tail...>
    : integral_constant<size_t, (is_same_v<Target, Head> ? 1 : 0)
                                    + type_count<Target, Tail...>::value>
{
};

template <typename Target, size_t I, typename... Types>
struct type_index;

template <typename Target, size_t I, typename Head, typename... Tail>
struct type_index<Target, I, Head, Tail...>
    : conditional_t<is_same_v<Target, Head>, integral_constant<size_t, I>,
                    type_index<Target, I + 1, Tail...>>
{
};

template <typename Indices, typename... Types>
struct tuple_impl;

template <size_t... Is, typename... Types>
struct tuple_impl<index_sequence<Is...>, Types...> : tuple_leaf<Is, Types>...
{
  constexpr tuple_impl () = default;

  template <typename... UTypes>
    requires (sizeof...(UTypes) == sizeof...(Types))
  constexpr explicit tuple_impl (UTypes &&...args) noexcept (
      (is_nothrow_constructible_v<Types, UTypes> && ...))
      : tuple_leaf<Is, Types> (ktl::forward<UTypes> (args))...
  {
  }

  constexpr tuple_impl (const tuple_impl &) = default;
  constexpr tuple_impl (tuple_impl &&) = default;
  constexpr tuple_impl &operator= (const tuple_impl &) = default;
  constexpr tuple_impl &operator= (tuple_impl &&) = default;

  template <size_t I>
  [[nodiscard]] constexpr nth_type_t<I, Types...> &
  get_elem () & noexcept
  {
    return static_cast<tuple_leaf<I, nth_type_t<I, Types...>> &> (*this).value;
  }

  template <size_t I>
  [[nodiscard]] constexpr const nth_type_t<I, Types...> &
  get_elem () const & noexcept
  {
    return static_cast<const tuple_leaf<I, nth_type_t<I, Types...>> &> (*this)
        .value;
  }

  template <size_t I>
  [[nodiscard]] constexpr nth_type_t<I, Types...> &&
  get_elem () && noexcept
  {
    using Elem = nth_type_t<I, Types...>;
    return ktl::forward<Elem> (
        static_cast<tuple_leaf<I, Elem> &> (*this).value);
  }

  template <size_t I>
  [[nodiscard]] constexpr const nth_type_t<I, Types...> &&
  get_elem () const && noexcept
  {
    using Elem = nth_type_t<I, Types...>;
    return ktl::forward<const Elem> (
        static_cast<const tuple_leaf<I, Elem> &> (*this).value);
  }
};

} // namespace detail

template <>
class tuple<>
{
public:
  constexpr tuple () noexcept = default;
  constexpr void swap (tuple &) noexcept {}
};

template <typename... Types>
class tuple
{
  using impl_t = detail::tuple_impl<make_index_sequence<sizeof...(Types)>,
                                    Types...>;

public:
  constexpr tuple ()
    requires ((is_default_constructible_v<Types> && ...))
  = default;

  constexpr tuple (const Types &...args)
    requires (sizeof...(Types) > 0
              && (is_copy_constructible_v<Types> && ...))
      : m_impl (args...)
  {
  }

  template <typename... UTypes>
    requires (sizeof...(UTypes) == sizeof...(Types)
              && !(sizeof...(UTypes) == 1
                   && is_same_v<remove_cvref_t<detail::nth_type_t<0, UTypes...>>,
                                tuple>)
              && (is_constructible_v<Types, UTypes> && ...))
  constexpr tuple (UTypes &&...args) noexcept (
      (is_nothrow_constructible_v<Types, UTypes> && ...))
      : m_impl (ktl::forward<UTypes> (args)...)
  {
  }

  constexpr tuple (const tuple &) = default;
  constexpr tuple (tuple &&) = default;
  constexpr tuple &operator= (const tuple &) = default;
  constexpr tuple &operator= (tuple &&) = default;

  template <typename... UTypes>
    requires (sizeof...(UTypes) == sizeof...(Types)
              && (is_assignable_v<Types &, const UTypes &> && ...))
  constexpr tuple &
  operator= (const tuple<UTypes...> &other)
  {
    assign_from (other, make_index_sequence<sizeof...(Types)>{});
    return *this;
  }

  template <typename... UTypes>
    requires (sizeof...(UTypes) == sizeof...(Types)
              && (is_assignable_v<Types &, UTypes &&> && ...))
  constexpr tuple &
  operator= (tuple<UTypes...> &&other)
  {
    assign_from (ktl::move (other), make_index_sequence<sizeof...(Types)>{});
    return *this;
  }

  constexpr void
  swap (tuple &other)
  {
    swap_impl (other, make_index_sequence<sizeof...(Types)>{});
  }

  template <size_t I>
  [[nodiscard]] constexpr decltype (auto)
  get_elem () & noexcept
  {
    return m_impl.template get_elem<I> ();
  }

  template <size_t I>
  [[nodiscard]] constexpr decltype (auto)
  get_elem () const & noexcept
  {
    return m_impl.template get_elem<I> ();
  }

  template <size_t I>
  [[nodiscard]] constexpr decltype (auto)
  get_elem () && noexcept
  {
    return ktl::move (m_impl).template get_elem<I> ();
  }

  template <size_t I>
  [[nodiscard]] constexpr decltype (auto)
  get_elem () const && noexcept
  {
    return ktl::move (m_impl).template get_elem<I> ();
  }

private:
  template <typename Other, size_t... Is>
  constexpr void
  assign_from (Other &&other, index_sequence<Is...>)
  {
    ((m_impl.template get_elem<Is> ()
      = ktl::forward<Other> (other).template get_elem<Is> ()),
     ...);
  }

  template <size_t... Is>
  constexpr void
  swap_impl (tuple &other, index_sequence<Is...>)
  {
    (ktl::swap (m_impl.template get_elem<Is> (),
                other.m_impl.template get_elem<Is> ()),
     ...);
  }

  impl_t m_impl;
};

template <typename... Types>
tuple (Types...) -> tuple<Types...>;

template <typename... Types>
struct tuple_size<tuple<Types...>>
    : integral_constant<size_t, sizeof...(Types)>
{
};

template <size_t I, typename... Types>
struct tuple_element<I, tuple<Types...>>
{
  static_assert (I < sizeof...(Types), "ktl::tuple index out of bounds");
  using type = detail::nth_type_t<I, Types...>;
};

template <size_t I, typename... Types>
[[nodiscard]] constexpr tuple_element_t<I, tuple<Types...>> &
get (tuple<Types...> &t) noexcept
{
  return t.template get_elem<I> ();
}

template <size_t I, typename... Types>
[[nodiscard]] constexpr const tuple_element_t<I, tuple<Types...>> &
get (const tuple<Types...> &t) noexcept
{
  return t.template get_elem<I> ();
}

template <size_t I, typename... Types>
[[nodiscard]] constexpr tuple_element_t<I, tuple<Types...>> &&
get (tuple<Types...> &&t) noexcept
{
  return ktl::move (t).template get_elem<I> ();
}

template <size_t I, typename... Types>
[[nodiscard]] constexpr const tuple_element_t<I, tuple<Types...>> &&
get (const tuple<Types...> &&t) noexcept
{
  return ktl::move (t).template get_elem<I> ();
}

template <typename T, typename... Types>
[[nodiscard]] constexpr T &
get (tuple<Types...> &t) noexcept
{
  static_assert (detail::type_count<T, Types...>::value == 1,
                 "ktl::get<T>(tuple) requires T to appear exactly once");
  return get<detail::type_index<T, 0, Types...>::value> (t);
}

template <typename T, typename... Types>
[[nodiscard]] constexpr const T &
get (const tuple<Types...> &t) noexcept
{
  static_assert (detail::type_count<T, Types...>::value == 1,
                 "ktl::get<T>(tuple) requires T to appear exactly once");
  return get<detail::type_index<T, 0, Types...>::value> (t);
}

template <typename T, typename... Types>
[[nodiscard]] constexpr T &&
get (tuple<Types...> &&t) noexcept
{
  static_assert (detail::type_count<T, Types...>::value == 1,
                 "ktl::get<T>(tuple) requires T to appear exactly once");
  return get<detail::type_index<T, 0, Types...>::value> (ktl::move (t));
}

template <typename T, typename... Types>
[[nodiscard]] constexpr const T &&
get (const tuple<Types...> &&t) noexcept
{
  static_assert (detail::type_count<T, Types...>::value == 1,
                 "ktl::get<T>(tuple) requires T to appear exactly once");
  return get<detail::type_index<T, 0, Types...>::value> (ktl::move (t));
}

template <typename... Types>
[[nodiscard]] constexpr tuple<decay_t<Types>...>
make_tuple (Types &&...args)
{
  return tuple<decay_t<Types>...> (ktl::forward<Types> (args)...);
}

template <typename... Types>
[[nodiscard]] constexpr tuple<Types &...>
tie (Types &...args) noexcept
{
  return tuple<Types &...> (args...);
}

template <typename... Types>
[[nodiscard]] constexpr tuple<Types &&...>
forward_as_tuple (Types &&...args) noexcept
{
  return tuple<Types &&...> (ktl::forward<Types> (args)...);
}

namespace detail
{

template <typename Tuple, size_t... Is>
constexpr auto
tuple_cat_one (Tuple &&t, index_sequence<Is...>)
{
  using TupleType = remove_cvref_t<Tuple>;
  return tuple<decay_t<tuple_element_t<Is, TupleType>>...> (
      ktl::get<Is> (ktl::forward<Tuple> (t))...);
}

template <typename F, typename Tuple, size_t... Is>
constexpr decltype (auto)
apply_impl (F &&f, Tuple &&t, index_sequence<Is...>)
{
  return ktl::invoke (ktl::forward<F> (f),
                      ktl::get<Is> (ktl::forward<Tuple> (t))...);
}

template <typename T, typename Tuple, size_t... Is>
constexpr T
make_from_tuple_impl (Tuple &&t, index_sequence<Is...>)
{
  return T (ktl::get<Is> (ktl::forward<Tuple> (t))...);
}

template <typename Tuple1, typename Tuple2, size_t... I1, size_t... I2>
constexpr auto
tuple_cat_two (Tuple1 &&t1, Tuple2 &&t2, index_sequence<I1...>,
               index_sequence<I2...>)
{
  return tuple<tuple_element_t<I1, remove_cvref_t<Tuple1>>...,
               tuple_element_t<I2, remove_cvref_t<Tuple2>>...> (
      ktl::get<I1> (ktl::forward<Tuple1> (t1))...,
      ktl::get<I2> (ktl::forward<Tuple2> (t2))...);
}

template <size_t I, typename... T1, typename... T2>
constexpr bool
tuple_eq_impl (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  if constexpr (I == sizeof...(T1))
    {
      return true;
    }
  else
    {
      return ktl::get<I> (lhs) == ktl::get<I> (rhs)
             && tuple_eq_impl<I + 1> (lhs, rhs);
    }
}

template <size_t I, typename... T1, typename... T2>
constexpr bool
tuple_lt_impl (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  if constexpr (I == sizeof...(T1))
    {
      return false;
    }
  else
    {
      if (ktl::get<I> (lhs) < ktl::get<I> (rhs))
        {
          return true;
        }
      if (ktl::get<I> (rhs) < ktl::get<I> (lhs))
        {
          return false;
        }
      return tuple_lt_impl<I + 1> (lhs, rhs);
    }
}

} // namespace detail

template <typename F, typename Tuple>
constexpr decltype (auto)
apply (F &&f, Tuple &&t)
{
  return detail::apply_impl (
      ktl::forward<F> (f), ktl::forward<Tuple> (t),
      make_index_sequence<tuple_size_v<remove_cvref_t<Tuple>>>{});
}

template <typename T, typename Tuple>
[[nodiscard]] constexpr T
make_from_tuple (Tuple &&t)
{
  return detail::make_from_tuple_impl<T> (
      ktl::forward<Tuple> (t),
      make_index_sequence<tuple_size_v<remove_cvref_t<Tuple>>>{});
}

[[nodiscard]] constexpr tuple<>
tuple_cat () noexcept
{
  return {};
}

template <typename... Types>
[[nodiscard]] constexpr auto
tuple_cat (tuple<Types...> values)
{
  return detail::tuple_cat_one (
      ktl::move (values), make_index_sequence<sizeof...(Types)>{});
}

template <typename Tuple>
[[nodiscard]] constexpr auto
tuple_cat (Tuple &&t)
{
  return ktl::forward<Tuple> (t);
}

template <typename Tuple1, typename Tuple2, typename... Rest>
[[nodiscard]] constexpr auto
tuple_cat (Tuple1 &&t1, Tuple2 &&t2, Rest &&...rest)
{
  auto merged = detail::tuple_cat_two (
      ktl::forward<Tuple1> (t1), ktl::forward<Tuple2> (t2),
      make_index_sequence<tuple_size_v<remove_cvref_t<Tuple1>>>{},
      make_index_sequence<tuple_size_v<remove_cvref_t<Tuple2>>>{});
  return tuple_cat (ktl::move (merged), ktl::forward<Rest> (rest)...);
}

template <typename... T1, typename... T2>
  requires (sizeof...(T1) == sizeof...(T2))
[[nodiscard]] constexpr bool
operator== (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  return detail::tuple_eq_impl<0> (lhs, rhs);
}

template <typename... T1, typename... T2>
  requires (sizeof...(T1) == sizeof...(T2))
[[nodiscard]] constexpr bool
operator!= (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  return !(lhs == rhs);
}

template <typename... T1, typename... T2>
  requires (sizeof...(T1) == sizeof...(T2))
[[nodiscard]] constexpr bool
operator< (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  return detail::tuple_lt_impl<0> (lhs, rhs);
}

template <typename... T1, typename... T2>
  requires (sizeof...(T1) == sizeof...(T2))
[[nodiscard]] constexpr bool
operator<= (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  return !(rhs < lhs);
}

template <typename... T1, typename... T2>
  requires (sizeof...(T1) == sizeof...(T2))
[[nodiscard]] constexpr bool
operator> (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  return rhs < lhs;
}

template <typename... T1, typename... T2>
  requires (sizeof...(T1) == sizeof...(T2))
[[nodiscard]] constexpr bool
operator>= (const tuple<T1...> &lhs, const tuple<T2...> &rhs)
{
  return !(lhs < rhs);
}

} // namespace ktl

namespace std
{

template <typename... Types>
struct tuple_size<ktl::tuple<Types...>>
    : ktl::integral_constant<size_t, sizeof...(Types)>
{
};

template <size_t I, typename... Types>
struct tuple_element<I, ktl::tuple<Types...>>
    : ktl::tuple_element<I, ktl::tuple<Types...>>
{
};

} // namespace std

#endif // KTL_TUPLE_H
