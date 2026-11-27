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

namespace ktl
{

namespace detail
{

template <typename T>
inline constexpr bool is_pointer_like_v
    = is_pointer_v<remove_cvref_t<T>>;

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
            && !detail::is_pointer_like_v<Object>)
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
                     ->* ktl::forward<Function> (declval<Function> ()))
                    (ktl::forward<Args> (declval<Args> ())...))
invoke (Function &&function, Object &&object, Args &&...args)
{
  return ((*ktl::forward<Object> (object))
          ->* ktl::forward<Function> (function))
         (ktl::forward<Args> (args)...);
}

template <typename Member, typename Object>
  requires (is_member_object_pointer_v<remove_cvref_t<Member>>
            && !detail::is_pointer_like_v<Object>)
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
                    ->* ktl::forward<Member> (declval<Member> ()))
invoke (Member &&member, Object &&object)
{
  return (*ktl::forward<Object> (object))
         ->* ktl::forward<Member> (member);
}

} // namespace ktl

#endif // KTL_FUNCTIONAL_H
