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
// Freestanding C++23 <functional> subset for the Lume kernel.

#ifndef KTL_FUNCTIONAL_H
#define KTL_FUNCTIONAL_H

#include <ktl/forward.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

namespace ktl
{

template <typename T>
class reference_wrapper;

namespace detail
{

template <typename T>
inline constexpr bool is_reference_wrapper_v = false;

template <typename T>
inline constexpr bool is_reference_wrapper_v<reference_wrapper<T>> = true;

template <typename T>
inline constexpr bool is_pointer_like_v
    = is_pointer_v<remove_cvref_t<T>>
      || requires (remove_reference_t<T> &value) { *value; };

} // namespace detail

template <typename Function, typename... Args>
  requires (!is_member_pointer_v<remove_cvref_t<Function>>)
constexpr decltype (ktl::forward<Function> (declval<Function> ())
                    (ktl::forward<Args> (declval<Args> ())...))
invoke (Function &&function, Args &&...args)
{
  return ktl::forward<Function> (function)
         (ktl::forward<Args> (args)...);
}

template <typename Function, typename Object, typename... Args>
  requires (is_member_function_pointer_v<remove_cvref_t<Function>>
            && !detail::is_pointer_like_v<Object>
            && !detail::is_reference_wrapper_v<remove_cvref_t<Object>>)
constexpr decltype ((ktl::forward<Object> (declval<Object> ())
                     .* ktl::forward<Function> (declval<Function> ()))
                    (ktl::forward<Args> (declval<Args> ())...))
invoke (Function &&function, Object &&object, Args &&...args)
{
  return (ktl::forward<Object> (object)
          .* ktl::forward<Function> (function))
         (ktl::forward<Args> (args)...);
}

template <typename Function, typename Object, typename... Args>
  requires (is_member_function_pointer_v<remove_cvref_t<Function>>
            && detail::is_pointer_like_v<Object>)
constexpr decltype (((*ktl::forward<Object> (declval<Object> ()))
                     .* ktl::forward<Function> (declval<Function> ()))
                    (ktl::forward<Args> (declval<Args> ())...))
invoke (Function &&function, Object &&object, Args &&...args)
{
  return ((*ktl::forward<Object> (object))
          .* ktl::forward<Function> (function))
         (ktl::forward<Args> (args)...);
}

template <typename Function, typename Object, typename... Args>
  requires (is_member_function_pointer_v<remove_cvref_t<Function>>
            && detail::is_reference_wrapper_v<remove_cvref_t<Object>>)
constexpr decltype ((ktl::forward<Object> (declval<Object> ()).get ()
                     .* ktl::forward<Function> (declval<Function> ()))
                    (ktl::forward<Args> (declval<Args> ())...))
invoke (Function &&function, Object &&object, Args &&...args)
{
  return (ktl::forward<Object> (object).get ()
          .* ktl::forward<Function> (function))
         (ktl::forward<Args> (args)...);
}

template <typename Member, typename Object>
  requires (is_member_object_pointer_v<remove_cvref_t<Member>>
            && !detail::is_pointer_like_v<Object>
            && !detail::is_reference_wrapper_v<remove_cvref_t<Object>>)
constexpr decltype (ktl::forward<Object> (declval<Object> ())
                    .* ktl::forward<Member> (declval<Member> ()))
invoke (Member &&member, Object &&object)
{
  return ktl::forward<Object> (object)
         .* ktl::forward<Member> (member);
}

template <typename Member, typename Object>
  requires (is_member_object_pointer_v<remove_cvref_t<Member>>
            && detail::is_pointer_like_v<Object>)
constexpr decltype ((*ktl::forward<Object> (declval<Object> ()))
                    .* ktl::forward<Member> (declval<Member> ()))
invoke (Member &&member, Object &&object)
{
  return (*ktl::forward<Object> (object))
         .* ktl::forward<Member> (member);
}

template <typename Member, typename Object>
  requires (is_member_object_pointer_v<remove_cvref_t<Member>>
            && detail::is_reference_wrapper_v<remove_cvref_t<Object>>)
constexpr decltype (ktl::forward<Object> (declval<Object> ()).get ()
                    .* ktl::forward<Member> (declval<Member> ()))
invoke (Member &&member, Object &&object)
{
  return ktl::forward<Object> (object).get ()
         .* ktl::forward<Member> (member);
}

namespace detail
{

template <size_t I, typename T>
struct bound_arg
{
  T value;
};

template <typename Indices, typename... BoundArgs>
struct bound_storage;

template <size_t... Is, typename... BoundArgs>
struct bound_storage<index_sequence<Is...>, BoundArgs...>
    : bound_arg<Is, BoundArgs>...
{
  template <typename... UArgs>
  constexpr explicit bound_storage (UArgs &&...args)
      : bound_arg<Is, BoundArgs>{ktl::forward<UArgs> (args)}...
  {
  }

  template <size_t I, typename Self>
  static constexpr decltype (auto)
  get_arg (Self &&self) noexcept
  {
    using leaf_t = bound_arg<I,
        typename decltype (select_type<I> (
            type_identity<BoundArgs>{}...))::type>;
    return (static_cast<
            conditional_t<is_lvalue_reference_v<Self>,
                          conditional_t<is_const_v<remove_reference_t<Self>>,
                                        const leaf_t &, leaf_t &>,
                          conditional_t<is_const_v<remove_reference_t<Self>>,
                                        const leaf_t &&, leaf_t &&>>> (self)
                .value);
  }

private:
  template <size_t Target, typename Head, typename... Tail>
  static constexpr auto
  select_type (Head, Tail... tail)
  {
    if constexpr (Target == 0)
      {
        return Head{};
      }
    else
      {
        return select_type<Target - 1> (tail...);
      }
  }
};

template <typename Function, typename... BoundArgs>
class bind_front_t
{
public:
  template <typename F, typename... Args>
  constexpr explicit bind_front_t (F &&function, Args &&...args)
      : m_function (ktl::forward<F> (function)),
        m_bound (ktl::forward<Args> (args)...)
  {
  }

  template <typename... CallArgs>
  constexpr decltype (auto)
  operator() (CallArgs &&...call_args) &
  {
    return call (*this, make_index_sequence<sizeof...(BoundArgs)>{},
                 ktl::forward<CallArgs> (call_args)...);
  }

  template <typename... CallArgs>
  constexpr decltype (auto)
  operator() (CallArgs &&...call_args) const &
  {
    return call (*this, make_index_sequence<sizeof...(BoundArgs)>{},
                 ktl::forward<CallArgs> (call_args)...);
  }

  template <typename... CallArgs>
  constexpr decltype (auto)
  operator() (CallArgs &&...call_args) &&
  {
    return call (ktl::move (*this),
                 make_index_sequence<sizeof...(BoundArgs)>{},
                 ktl::forward<CallArgs> (call_args)...);
  }

  template <typename... CallArgs>
  constexpr decltype (auto)
  operator() (CallArgs &&...call_args) const &&
  {
    return call (ktl::move (*this),
                 make_index_sequence<sizeof...(BoundArgs)>{},
                 ktl::forward<CallArgs> (call_args)...);
  }

private:
  using storage_t
      = bound_storage<make_index_sequence<sizeof...(BoundArgs)>, BoundArgs...>;

  template <typename Self, size_t... Is, typename... CallArgs>
  static constexpr decltype (auto)
  call (Self &&self, index_sequence<Is...>, CallArgs &&...call_args)
  {
    return ktl::invoke (
        ktl::forward<Self> (self).m_function,
        storage_t::template get_arg<Is> (ktl::forward<Self> (self).m_bound)...,
        ktl::forward<CallArgs> (call_args)...);
  }

  Function m_function;
  storage_t m_bound;
};

} // namespace detail

template <typename Function, typename... Args>
[[nodiscard]] constexpr auto
bind_front (Function &&function, Args &&...args)
{
  return detail::bind_front_t<decay_t<Function>, decay_t<Args>...> (
      ktl::forward<Function> (function), ktl::forward<Args> (args)...);
}

} // namespace ktl

#endif // KTL_FUNCTIONAL_H
