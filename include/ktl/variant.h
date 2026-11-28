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
// Freestanding C++23 <variant> subset for the Lume kernel.

#ifndef KTL_VARIANT_H
#define KTL_VARIANT_H

#include <ktl/detail/verbose_abort.h>
#include <ktl/functional.h>
#include <ktl/memory.h>
#include <ktl/new.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <linux/types.h>
#include <lume/new.h>

namespace ktl
{

inline constexpr size_t variant_npos = static_cast<size_t> (-1);

struct monostate
{
};

[[nodiscard]] constexpr bool
operator== (monostate, monostate) noexcept
{
  return true;
}

[[nodiscard]] constexpr bool
operator!= (monostate, monostate) noexcept
{
  return false;
}

[[nodiscard]] constexpr bool
operator< (monostate, monostate) noexcept
{
  return false;
}

[[nodiscard]] constexpr bool
operator<= (monostate, monostate) noexcept
{
  return true;
}

[[nodiscard]] constexpr bool
operator> (monostate, monostate) noexcept
{
  return false;
}

[[nodiscard]] constexpr bool
operator>= (monostate, monostate) noexcept
{
  return true;
}

template <typename... Types>
class variant;

template <typename T>
struct variant_size;

template <typename T>
struct variant_size<const T> : variant_size<T>
{
};

template <typename T>
struct variant_size<volatile T> : variant_size<T>
{
};

template <typename T>
struct variant_size<const volatile T> : variant_size<T>
{
};

template <typename... Types>
struct variant_size<variant<Types...>>
    : integral_constant<size_t, sizeof...(Types)>
{
};

template <typename T>
inline constexpr size_t variant_size_v = variant_size<T>::value;

namespace detail
{

template <size_t I, typename... Types>
struct variant_nth;

template <typename Head, typename... Tail>
struct variant_nth<0, Head, Tail...>
{
  using type = Head;
};

template <size_t I, typename Head, typename... Tail>
struct variant_nth<I, Head, Tail...> : variant_nth<I - 1, Tail...>
{
};

template <typename Target, typename... Types>
struct variant_count;

template <typename Target>
struct variant_count<Target> : integral_constant<size_t, 0>
{
};

template <typename Target, typename Head, typename... Tail>
struct variant_count<Target, Head, Tail...>
    : integral_constant<size_t, (is_same_v<Target, Head> ? 1 : 0)
                                    + variant_count<Target, Tail...>::value>
{
};

template <typename Target, size_t I, typename... Types>
struct variant_index;

template <typename Target, size_t I>
struct variant_index<Target, I> : integral_constant<size_t, variant_npos>
{
};

template <typename Target, size_t I, typename Head, typename... Tail>
struct variant_index<Target, I, Head, Tail...>
    : conditional_t<is_same_v<Target, Head>, integral_constant<size_t, I>,
                    variant_index<Target, I + 1, Tail...>>
{
};

template <typename T, typename... Types>
inline constexpr size_t variant_index_v = variant_index<T, 0, Types...>::value;

template <typename... Types>
consteval size_t
max_sizeof () noexcept
{
  size_t m = 1;
  ((m = sizeof (Types) > m ? sizeof (Types) : m), ...);
  return m;
}

template <typename... Types>
consteval size_t
max_alignof () noexcept
{
  size_t m = 1;
  ((m = alignof (Types) > m ? alignof (Types) : m), ...);
  return m;
}

template <typename T>
struct is_in_place_tag : false_type
{
};

template <typename T>
struct is_in_place_tag<in_place_type_t<T>> : true_type
{
};

template <size_t I>
struct is_in_place_tag<in_place_index_t<I>> : true_type
{
};

template <size_t I, typename Ti>
struct overload_leaf
{
  static integral_constant<size_t, I> match (Ti);
};

template <typename Indices, typename... Types>
struct overload_set;

template <size_t... Is, typename... Types>
struct overload_set<index_sequence<Is...>, Types...>
    : overload_leaf<Is, Types>...
{
  using overload_leaf<Is, Types>::match...;
};

template <typename U, typename... Types>
using best_match_index_t = decltype (
    overload_set<make_index_sequence<sizeof...(Types)>, Types...>::match (
        declval<U> ()));

} // namespace detail

template <size_t I, typename T>
struct variant_alternative;

template <size_t I, typename T>
struct variant_alternative<I, const T>
{
  using type = const typename variant_alternative<I, T>::type;
};

template <size_t I, typename T>
struct variant_alternative<I, volatile T>
{
  using type = volatile typename variant_alternative<I, T>::type;
};

template <size_t I, typename T>
struct variant_alternative<I, const volatile T>
{
  using type = const volatile typename variant_alternative<I, T>::type;
};

template <size_t I, typename... Types>
struct variant_alternative<I, variant<Types...>>
{
  static_assert (I < sizeof...(Types), "ktl::variant index out of bounds");
  using type = typename detail::variant_nth<I, Types...>::type;
};

template <size_t I, typename T>
using variant_alternative_t = typename variant_alternative<I, T>::type;

template <typename... Types>
class variant
{
  static_assert (sizeof...(Types) > 0,
                 "ktl::variant must have at least one alternative");
  static_assert ((!is_reference_v<Types> && ...),
                 "ktl::variant cannot hold reference types");
  static_assert ((!is_void_v<Types> && ...),
                 "ktl::variant cannot hold void");

  static constexpr size_t k_storage_size = detail::max_sizeof<Types...> ();
  static constexpr size_t k_storage_align = detail::max_alignof<Types...> ();

public:
  using first_type = typename detail::variant_nth<0, Types...>::type;

  variant () noexcept (is_nothrow_constructible_v<first_type>)
    requires (is_default_constructible_v<first_type>)
      : m_index (0)
  {
    construct_at_index<0> ();
  }

  template <size_t I, typename... Args>
    requires (I < sizeof...(Types)
              && is_constructible_v<variant_alternative_t<I, variant>, Args...>)
  explicit variant (in_place_index_t<I>, Args &&...args) noexcept (
      is_nothrow_constructible_v<variant_alternative_t<I, variant>, Args...>)
      : m_index (I)
  {
    construct_at_index<I> (ktl::forward<Args> (args)...);
  }

  template <typename T, typename... Args>
    requires (detail::variant_count<T, Types...>::value == 1
              && is_constructible_v<T, Args...>)
  explicit variant (in_place_type_t<T>, Args &&...args) noexcept (
      is_nothrow_constructible_v<T, Args...>)
      : m_index (detail::variant_index_v<T, Types...>)
  {
    construct_at_index<detail::variant_index_v<T, Types...>> (
        ktl::forward<Args> (args)...);
  }

  template <typename U,
            size_t I = detail::best_match_index_t<U, Types...>::value,
            typename Target = variant_alternative_t<I, variant>>
    requires (!is_same_v<remove_cvref_t<U>, variant>
              && !detail::is_in_place_tag<remove_cvref_t<U>>::value
              && is_constructible_v<Target, U>)
  variant (U &&value) noexcept (is_nothrow_constructible_v<Target, U>)
      : m_index (I)
  {
    construct_at_index<I> (ktl::forward<U> (value));
  }

  variant (const variant &other)
    requires ((is_copy_constructible_v<Types> && ...))
      : m_index (other.m_index)
  {
    copy_construct_from (other);
  }

  variant (variant &&other) noexcept (
      (is_nothrow_move_constructible_v<Types> && ...))
    requires ((is_move_constructible_v<Types> && ...))
      : m_index (other.m_index)
  {
    move_construct_from (ktl::move (other));
  }

  ~variant () noexcept { destroy_current (); }

  variant &
  operator= (const variant &other)
    requires ((is_copy_constructible_v<Types> && ...))
  {
    if (this == &other)
      {
        return *this;
      }
    destroy_current ();
    m_index = other.m_index;
    copy_construct_from (other);
    return *this;
  }

  variant &
  operator= (variant &&other) noexcept (
      (is_nothrow_move_constructible_v<Types> && ...))
    requires ((is_move_constructible_v<Types> && ...))
  {
    if (this == &other)
      {
        return *this;
      }
    destroy_current ();
    m_index = other.m_index;
    move_construct_from (ktl::move (other));
    return *this;
  }

  template <typename U,
            size_t I = detail::best_match_index_t<U, Types...>::value,
            typename Target = variant_alternative_t<I, variant>>
    requires (!is_same_v<remove_cvref_t<U>, variant>
              && is_constructible_v<Target, U>)
  variant &
  operator= (U &&value)
  {
    if (m_index == I)
      {
        if constexpr (is_assignable_v<Target &, U>)
          {
            *ptr_at<I> () = ktl::forward<U> (value);
            return *this;
          }
      }
    destroy_current ();
    m_index = I;
    construct_at_index<I> (ktl::forward<U> (value));
    return *this;
  }

  template <size_t I, typename... Args>
    requires (I < sizeof...(Types)
              && is_constructible_v<variant_alternative_t<I, variant>, Args...>)
  variant_alternative_t<I, variant> &
  emplace (Args &&...args)
  {
    destroy_current ();
    m_index = I;
    construct_at_index<I> (ktl::forward<Args> (args)...);
    return *ptr_at<I> ();
  }

  template <typename T, typename... Args>
    requires (detail::variant_count<T, Types...>::value == 1
              && is_constructible_v<T, Args...>)
  T &
  emplace (Args &&...args)
  {
    return emplace<detail::variant_index_v<T, Types...>> (
        ktl::forward<Args> (args)...);
  }

  [[nodiscard]] constexpr size_t
  index () const noexcept
  {
    return m_index;
  }

  [[nodiscard]] constexpr bool
  valueless_by_exception () const noexcept
  {
    return m_index == variant_npos;
  }

  void
  swap (variant &other) noexcept (
      (is_nothrow_move_constructible_v<Types> && ...))
  {
    if (this == &other)
      {
        return;
      }
    variant tmp (ktl::move (other));
    other = ktl::move (*this);
    *this = ktl::move (tmp);
  }

  template <size_t I>
  [[nodiscard]] variant_alternative_t<I, variant> *
  ptr_at () noexcept
  {
    using Alt = variant_alternative_t<I, variant>;
    return ktl::launder (reinterpret_cast<Alt *> (m_storage));
  }

  template <size_t I>
  [[nodiscard]] const variant_alternative_t<I, variant> *
  ptr_at () const noexcept
  {
    using Alt = variant_alternative_t<I, variant>;
    return ktl::launder (reinterpret_cast<const Alt *> (m_storage));
  }

private:
  template <size_t I, typename... Args>
  void
  construct_at_index (Args &&...args)
  {
    using Alt = variant_alternative_t<I, variant>;
    ::new (static_cast<void *> (m_storage)) Alt (ktl::forward<Args> (args)...);
  }

  template <size_t I = 0>
  void
  destroy_current () noexcept
  {
    if constexpr (I < sizeof...(Types))
      {
        if (m_index == I)
          {
            using Alt = variant_alternative_t<I, variant>;
            if constexpr (!is_trivially_destructible_v<Alt>)
              {
                ptr_at<I> ()->~Alt ();
              }
            return;
          }
        destroy_current<I + 1> ();
      }
  }

  template <size_t I = 0>
  void
  copy_construct_from (const variant &other)
  {
    if constexpr (I < sizeof...(Types))
      {
        if (other.m_index == I)
          {
            construct_at_index<I> (*other.ptr_at<I> ());
            return;
          }
        copy_construct_from<I + 1> (other);
      }
  }

  template <size_t I = 0>
  void
  move_construct_from (variant &&other) noexcept
  {
    if constexpr (I < sizeof...(Types))
      {
        if (other.m_index == I)
          {
            construct_at_index<I> (ktl::move (*other.ptr_at<I> ()));
            return;
          }
        move_construct_from<I + 1> (ktl::move (other));
      }
  }

  alignas (k_storage_align) unsigned char m_storage[k_storage_size];
  size_t m_index;
};

template <typename T, typename... Types>
[[nodiscard]] constexpr bool
holds_alternative (const variant<Types...> &v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return v.index () == detail::variant_index_v<T, Types...>;
}

template <size_t I, typename... Types>
[[nodiscard]] variant_alternative_t<I, variant<Types...>> &
get (variant<Types...> &v) noexcept
{
  if (v.index () != I)
    {
      detail::__ktl_verbose_abort ("ktl::variant::get: wrong alternative");
    }
  return *v.template ptr_at<I> ();
}

template <size_t I, typename... Types>
[[nodiscard]] const variant_alternative_t<I, variant<Types...>> &
get (const variant<Types...> &v) noexcept
{
  if (v.index () != I)
    {
      detail::__ktl_verbose_abort ("ktl::variant::get: wrong alternative");
    }
  return *v.template ptr_at<I> ();
}

template <size_t I, typename... Types>
[[nodiscard]] variant_alternative_t<I, variant<Types...>> &&
get (variant<Types...> &&v) noexcept
{
  if (v.index () != I)
    {
      detail::__ktl_verbose_abort ("ktl::variant::get: wrong alternative");
    }
  return ktl::move (*v.template ptr_at<I> ());
}

template <size_t I, typename... Types>
[[nodiscard]] const variant_alternative_t<I, variant<Types...>> &&
get (const variant<Types...> &&v) noexcept
{
  if (v.index () != I)
    {
      detail::__ktl_verbose_abort ("ktl::variant::get: wrong alternative");
    }
  return ktl::move (*v.template ptr_at<I> ());
}

template <typename T, typename... Types>
[[nodiscard]] T &
get (variant<Types...> &v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return get<detail::variant_index_v<T, Types...>> (v);
}

template <typename T, typename... Types>
[[nodiscard]] const T &
get (const variant<Types...> &v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return get<detail::variant_index_v<T, Types...>> (v);
}

template <typename T, typename... Types>
[[nodiscard]] T &&
get (variant<Types...> &&v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return get<detail::variant_index_v<T, Types...>> (ktl::move (v));
}

template <typename T, typename... Types>
[[nodiscard]] const T &&
get (const variant<Types...> &&v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return get<detail::variant_index_v<T, Types...>> (ktl::move (v));
}

template <size_t I, typename... Types>
[[nodiscard]] variant_alternative_t<I, variant<Types...>> *
get_if (variant<Types...> *v) noexcept
{
  if (!v || v->index () != I)
    {
      return nullptr;
    }
  return v->template ptr_at<I> ();
}

template <size_t I, typename... Types>
[[nodiscard]] const variant_alternative_t<I, variant<Types...>> *
get_if (const variant<Types...> *v) noexcept
{
  if (!v || v->index () != I)
    {
      return nullptr;
    }
  return v->template ptr_at<I> ();
}

template <typename T, typename... Types>
[[nodiscard]] T *
get_if (variant<Types...> *v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return get_if<detail::variant_index_v<T, Types...>> (v);
}

template <typename T, typename... Types>
[[nodiscard]] const T *
get_if (const variant<Types...> *v) noexcept
{
  static_assert (detail::variant_count<T, Types...>::value == 1,
                 "T must appear exactly once in ktl::variant");
  return get_if<detail::variant_index_v<T, Types...>> (v);
}

namespace detail
{

template <typename R, typename Visitor, size_t I, typename Variant,
          typename... RestVariants>
R
visit_dispatch (Visitor &&visitor, Variant &&first, RestVariants &&...rest)
{
  using Var = remove_cvref_t<Variant>;
  constexpr size_t N = variant_size_v<Var>;
  if constexpr (I + 1 < N)
    {
      if (first.index () == I)
        {
          if constexpr (sizeof...(RestVariants) == 0)
            {
              return ktl::invoke (
                  ktl::forward<Visitor> (visitor),
                  ktl::get<I> (ktl::forward<Variant> (first)));
            }
          else
            {
              auto bound = [&] (auto &&...args) -> R {
                return ktl::invoke (
                    ktl::forward<Visitor> (visitor),
                    ktl::get<I> (ktl::forward<Variant> (first)),
                    ktl::forward<decltype (args)> (args)...);
              };
              return visit_dispatch<R, decltype (bound) &, 0> (
                  bound, ktl::forward<RestVariants> (rest)...);
            }
        }
      return visit_dispatch<R, Visitor, I + 1> (
          ktl::forward<Visitor> (visitor), ktl::forward<Variant> (first),
          ktl::forward<RestVariants> (rest)...);
    }
  else
    {
      if constexpr (sizeof...(RestVariants) == 0)
        {
          return ktl::invoke (ktl::forward<Visitor> (visitor),
                              ktl::get<I> (ktl::forward<Variant> (first)));
        }
      else
        {
          auto bound = [&] (auto &&...args) -> R {
            return ktl::invoke (ktl::forward<Visitor> (visitor),
                                ktl::get<I> (ktl::forward<Variant> (first)),
                                ktl::forward<decltype (args)> (args)...);
          };
          return visit_dispatch<R, decltype (bound) &, 0> (
              bound, ktl::forward<RestVariants> (rest)...);
        }
    }
}

template <size_t I, typename... Types>
bool
variant_eq_impl (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  if constexpr (I < sizeof...(Types))
    {
      if (lhs.index () == I)
        {
          return ktl::get<I> (lhs) == ktl::get<I> (rhs);
        }
      return variant_eq_impl<I + 1> (lhs, rhs);
    }
  return true;
}

template <size_t I, typename... Types>
bool
variant_lt_impl (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  if constexpr (I < sizeof...(Types))
    {
      if (lhs.index () == I)
        {
          return ktl::get<I> (lhs) < ktl::get<I> (rhs);
        }
      return variant_lt_impl<I + 1> (lhs, rhs);
    }
  return false;
}

} // namespace detail

template <typename Visitor, typename... Variants>
decltype (auto)
visit (Visitor &&visitor, Variants &&...variants)
{
  static_assert (sizeof...(Variants) > 0,
                 "ktl::visit requires at least one variant");
  using R = invoke_result_t<Visitor,
                            decltype (ktl::get<0> (
                                ktl::forward<Variants> (variants)))...>;
  return detail::visit_dispatch<R, Visitor, 0> (
      ktl::forward<Visitor> (visitor), ktl::forward<Variants> (variants)...);
}

template <typename... Types>
[[nodiscard]] bool
operator== (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  if (lhs.index () != rhs.index ())
    {
      return false;
    }
  return detail::variant_eq_impl<0> (lhs, rhs);
}

template <typename... Types>
[[nodiscard]] bool
operator!= (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  return !(lhs == rhs);
}

template <typename... Types>
[[nodiscard]] bool
operator< (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  if (lhs.index () != rhs.index ())
    {
      return lhs.index () < rhs.index ();
    }
  return detail::variant_lt_impl<0> (lhs, rhs);
}

template <typename... Types>
[[nodiscard]] bool
operator<= (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  return !(rhs < lhs);
}

template <typename... Types>
[[nodiscard]] bool
operator> (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  return rhs < lhs;
}

template <typename... Types>
[[nodiscard]] bool
operator>= (const variant<Types...> &lhs, const variant<Types...> &rhs)
{
  return !(lhs < rhs);
}

} // namespace ktl

#endif // KTL_VARIANT_H
