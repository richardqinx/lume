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
// Freestanding C++23 <concepts> subset for the Lume kernel.

#ifndef KTL_CONCEPTS_H
#define KTL_CONCEPTS_H

#include <ktl/declval.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

namespace ktl
{

template <typename T, typename U>
concept same_as = is_same_v<T, U> && is_same_v<U, T>;

template <typename T>
concept integral = is_integral_v<T>;

template <typename T>
concept signed_integral = integral<T> && is_signed_v<T>;

template <typename T>
concept unsigned_integral = integral<T> && is_unsigned_v<T>;

template <typename T, typename... Args>
concept constructible_from = is_constructible_v<T, Args...>;

template <typename From, typename To>
concept convertible_to = is_convertible_v<From, To>
                          && requires {
                               static_cast<To> (declval<From> ());
                             };

template <typename T>
concept default_initializable = constructible_from<T>;

template <typename T>
concept destructible = is_destructible_v<T>;

template <typename T>
concept move_constructible = is_move_constructible_v<T>;

template <typename T>
concept copy_constructible = is_copy_constructible_v<T>;

template <typename T>
concept movable = is_move_constructible_v<T> && is_move_assignable_v<T>
                  && requires (T &a, T &b) {
                       ktl::swap (a, b);
                     };

template <typename T>
concept copyable = copy_constructible<T> && is_copy_assignable_v<T> && movable<T>;

template <typename Base, typename Derived>
concept derived_from = is_base_of_v<Base, Derived>
                       && is_convertible_v<const volatile Derived *,
                                           const volatile Base *>;

namespace detail
{

template <typename T, typename U>
using conditional_common_reference_t
    = decltype (false ? declval<T> () : declval<U> ());

} // namespace detail

template <typename T, typename U>
concept common_reference_with
    = requires {
        typename detail::conditional_common_reference_t<T, U>;
        typename detail::conditional_common_reference_t<U, T>;
      }
      && same_as<detail::conditional_common_reference_t<T, U>,
                 detail::conditional_common_reference_t<U, T>>
      && convertible_to<T, detail::conditional_common_reference_t<T, U>>
      && convertible_to<U, detail::conditional_common_reference_t<T, U>>;

template <typename T, typename U>
concept common_with
    = common_reference_with<const remove_reference_t<T> &, 
                            const remove_reference_t<U> &>;

template <typename T, typename U>
concept assignable_from = is_lvalue_reference_v<T>
                          && requires (T lhs, U &&rhs) {
                            { lhs = static_cast<U &&> (rhs) } -> same_as<T>;
                          };

template <typename F, typename... Args>
concept invocable = is_invocable_v<F, Args...>;

template <typename F, typename... Args>
concept regular_invocable = invocable<F, Args...>;

template <typename F, typename... Args>
concept predicate = regular_invocable<F, Args...>
                    && is_convertible_v<invoke_result_t<F, Args...>, bool>;

template <typename T>
concept equality_comparable = requires (const T &a, const T &b) {
  { a == b } -> convertible_to<bool>;
  { a != b } -> convertible_to<bool>;
};

template <typename T, typename U>
concept equality_comparable_with = equality_comparable<T>
                                  && equality_comparable<U>
                                  && requires (const T &t, const U &u) {
                                    { t == u } -> convertible_to<bool>;
                                    { t != u } -> convertible_to<bool>;
                                    { u == t } -> convertible_to<bool>;
                                    { u != t } -> convertible_to<bool>;
                                  };

template <typename T>
concept totally_ordered = equality_comparable<T>
                          && requires (const T &a, const T &b) {
                            { a < b } -> convertible_to<bool>;
                            { a > b } -> convertible_to<bool>;
                            { a <= b } -> convertible_to<bool>;
                            { a >= b } -> convertible_to<bool>;
                          };

template <typename T, typename U>
concept totally_ordered_with = totally_ordered<T> && totally_ordered<U>
                               && equality_comparable_with<T, U>;

template <typename T>
concept swappable = requires (T &a, T &b) {
  ktl::swap (a, b);
};

template <typename T, typename U>
concept swappable_with = swappable<T> && swappable<U>
                         && requires (T &&t, U &&u) {
                           ktl::swap (static_cast<T &&> (t),
                                      static_cast<U &&> (u));
                           ktl::swap (static_cast<U &&> (u),
                                      static_cast<T &&> (t));
                         };

template <typename R, typename T, typename U>
concept relation = predicate<R, T, T> && predicate<R, U, U>
                   && predicate<R, T, U> && predicate<R, U, T>;

template <typename R, typename T, typename U>
concept equivalence_relation = relation<R, T, U>;

template <typename R, typename T, typename U>
concept strict_weak_order = relation<R, T, U>;

template <typename T>
concept semiregular = copyable<T> && default_initializable<T>;

template <typename T>
concept regular = semiregular<T> && equality_comparable<T>;

} // namespace ktl

#endif // KTL_CONCEPTS_H
