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
// Freestanding C++23 <type_traits> subset for the Lume kernel.

#ifndef KTL_TYPE_TRAITS_H
#define KTL_TYPE_TRAITS_H

#include <linux/types.h>

namespace ktl
{

template <typename T, T V>
struct integral_constant
{
  static constexpr T value = V;
  using value_type = T;
  using type = integral_constant;

  constexpr operator value_type () const noexcept { return value; }
  constexpr value_type operator() () const noexcept { return value; }
};

template <bool B>
using bool_constant = integral_constant<bool, B>;

using true_type = bool_constant<true>;
using false_type = bool_constant<false>;

template <typename...>
using void_t = void;

template <typename T>
struct type_identity
{
  using type = T;
};

template <typename T>
using type_identity_t = typename type_identity<T>::type;

template <bool B, typename T = void>
struct enable_if
{
};

template <typename T>
struct enable_if<true, T>
{
  using type = T;
};

template <bool B, typename T = void>
using enable_if_t = typename enable_if<B, T>::type;

template <bool B, typename T, typename F>
struct conditional
{
  using type = T;
};

template <typename T, typename F>
struct conditional<false, T, F>
{
  using type = F;
};

template <bool B, typename T, typename F>
using conditional_t = typename conditional<B, T, F>::type;

// Logical metafunctions.

template <typename...>
struct conjunction : true_type
{
};

template <typename B1>
struct conjunction<B1> : B1
{
};

template <typename B1, typename... Bn>
struct conjunction<B1, Bn...>
    : conditional_t<bool (B1::value), conjunction<Bn...>, B1>
{
};

template <typename... B>
inline constexpr bool conjunction_v = conjunction<B...>::value;

template <typename...>
struct disjunction : false_type
{
};

template <typename B1>
struct disjunction<B1> : B1
{
};

template <typename B1, typename... Bn>
struct disjunction<B1, Bn...>
    : conditional_t<bool (B1::value), B1, disjunction<Bn...>>
{
};

template <typename... B>
inline constexpr bool disjunction_v = disjunction<B...>::value;

template <typename B>
struct negation : bool_constant<!bool (B::value)>
{
};

template <typename B>
inline constexpr bool negation_v = negation<B>::value;

// Const-volatility and reference transformations.

template <typename T>
struct remove_const
{
  using type = T;
};

template <typename T>
struct remove_const<const T>
{
  using type = T;
};

template <typename T>
using remove_const_t = typename remove_const<T>::type;

template <typename T>
struct remove_volatile
{
  using type = T;
};

template <typename T>
struct remove_volatile<volatile T>
{
  using type = T;
};

template <typename T>
using remove_volatile_t = typename remove_volatile<T>::type;

template <typename T>
struct remove_cv
{
  using type = remove_volatile_t<remove_const_t<T>>;
};

template <typename T>
using remove_cv_t = typename remove_cv<T>::type;

template <typename T>
struct add_const
{
  using type = const T;
};

template <typename T>
using add_const_t = typename add_const<T>::type;

template <typename T>
struct add_volatile
{
  using type = volatile T;
};

template <typename T>
using add_volatile_t = typename add_volatile<T>::type;

template <typename T>
struct add_cv
{
  using type = const volatile T;
};

template <typename T>
using add_cv_t = typename add_cv<T>::type;

template <typename T>
struct remove_reference
{
  using type = T;
};

template <typename T>
struct remove_reference<T &>
{
  using type = T;
};

template <typename T>
struct remove_reference<T &&>
{
  using type = T;
};

template <typename T>
using remove_reference_t = typename remove_reference<T>::type;

template <typename T>
struct remove_cvref
{
  using type = remove_cv_t<remove_reference_t<T>>;
};

template <typename T>
using remove_cvref_t = typename remove_cvref<T>::type;

namespace detail
{

template <typename T>
auto try_add_lvalue_reference (int) -> type_identity<T &>;
template <typename T>
auto try_add_lvalue_reference (...) -> type_identity<T>;

template <typename T>
auto try_add_rvalue_reference (int) -> type_identity<T &&>;
template <typename T>
auto try_add_rvalue_reference (...) -> type_identity<T>;

template <typename T>
auto try_add_pointer (int) -> type_identity<remove_reference_t<T> *>;
template <typename T>
auto try_add_pointer (...) -> type_identity<T>;

} // namespace detail

template <typename T>
struct add_lvalue_reference : decltype (detail::try_add_lvalue_reference<T> (0))
{
};

template <typename T>
using add_lvalue_reference_t = typename add_lvalue_reference<T>::type;

template <typename T>
struct add_rvalue_reference : decltype (detail::try_add_rvalue_reference<T> (0))
{
};

template <typename T>
using add_rvalue_reference_t = typename add_rvalue_reference<T>::type;

template <typename T>
add_rvalue_reference_t<T> declval () noexcept;

// Pointer and array transformations.

template <typename T>
struct remove_pointer
{
  using type = T;
};

template <typename T>
struct remove_pointer<T *>
{
  using type = T;
};

template <typename T>
struct remove_pointer<T *const>
{
  using type = T;
};

template <typename T>
struct remove_pointer<T *volatile>
{
  using type = T;
};

template <typename T>
struct remove_pointer<T *const volatile>
{
  using type = T;
};

template <typename T>
using remove_pointer_t = typename remove_pointer<T>::type;

template <typename T>
struct add_pointer : decltype (detail::try_add_pointer<T> (0))
{
};

template <typename T>
using add_pointer_t = typename add_pointer<T>::type;

template <typename T>
struct remove_extent
{
  using type = T;
};

template <typename T>
struct remove_extent<T[]>
{
  using type = T;
};

template <typename T, size_t N>
struct remove_extent<T[N]>
{
  using type = T;
};

template <typename T>
using remove_extent_t = typename remove_extent<T>::type;

template <typename T>
struct remove_all_extents
{
  using type = T;
};

template <typename T>
struct remove_all_extents<T[]>
{
  using type = typename remove_all_extents<T>::type;
};

template <typename T, size_t N>
struct remove_all_extents<T[N]>
{
  using type = typename remove_all_extents<T>::type;
};

template <typename T>
using remove_all_extents_t = typename remove_all_extents<T>::type;

// Primary and composite type categories.

template <typename T, typename U>
struct is_same : false_type
{
};

template <typename T>
struct is_same<T, T> : true_type
{
};

template <typename T, typename U>
inline constexpr bool is_same_v = is_same<T, U>::value;

template <typename T>
struct is_void : is_same<void, remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_void_v = is_void<T>::value;

template <typename T>
struct is_null_pointer : is_same<decltype (nullptr), remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_null_pointer_v = is_null_pointer<T>::value;

template <typename T>
struct is_const : false_type
{
};

template <typename T>
struct is_const<const T> : true_type
{
};

template <typename T>
inline constexpr bool is_const_v = is_const<T>::value;

template <typename T>
struct is_volatile : false_type
{
};

template <typename T>
struct is_volatile<volatile T> : true_type
{
};

template <typename T>
inline constexpr bool is_volatile_v = is_volatile<T>::value;

template <typename T>
struct is_lvalue_reference : false_type
{
};

template <typename T>
struct is_lvalue_reference<T &> : true_type
{
};

template <typename T>
inline constexpr bool is_lvalue_reference_v = is_lvalue_reference<T>::value;

template <typename T>
struct is_rvalue_reference : false_type
{
};

template <typename T>
struct is_rvalue_reference<T &&> : true_type
{
};

template <typename T>
inline constexpr bool is_rvalue_reference_v = is_rvalue_reference<T>::value;

template <typename T>
struct is_reference
    : bool_constant<is_lvalue_reference_v<T> || is_rvalue_reference_v<T>>
{
};

template <typename T>
inline constexpr bool is_reference_v = is_reference<T>::value;

template <typename T>
struct is_array : false_type
{
};

template <typename T>
struct is_array<T[]> : true_type
{
};

template <typename T, size_t N>
struct is_array<T[N]> : true_type
{
};

template <typename T>
inline constexpr bool is_array_v = is_array<T>::value;

template <typename T>
struct is_bounded_array : false_type
{
};

template <typename T, size_t N>
struct is_bounded_array<T[N]> : true_type
{
};

template <typename T>
inline constexpr bool is_bounded_array_v = is_bounded_array<T>::value;

template <typename T>
struct is_unbounded_array : false_type
{
};

template <typename T>
struct is_unbounded_array<T[]> : true_type
{
};

template <typename T>
inline constexpr bool is_unbounded_array_v = is_unbounded_array<T>::value;

namespace detail
{

template <typename T>
struct is_pointer_helper : false_type
{
};

template <typename T>
struct is_pointer_helper<T *> : true_type
{
};

template <typename T>
struct is_integral_helper : false_type
{
};

template <>
struct is_integral_helper<bool> : true_type
{
};
template <>
struct is_integral_helper<char> : true_type
{
};
template <>
struct is_integral_helper<signed char> : true_type
{
};
template <>
struct is_integral_helper<unsigned char> : true_type
{
};
template <>
struct is_integral_helper<char8_t> : true_type
{
};
template <>
struct is_integral_helper<char16_t> : true_type
{
};
template <>
struct is_integral_helper<char32_t> : true_type
{
};
template <>
struct is_integral_helper<wchar_t> : true_type
{
};
template <>
struct is_integral_helper<short> : true_type
{
};
template <>
struct is_integral_helper<unsigned short> : true_type
{
};
template <>
struct is_integral_helper<int> : true_type
{
};
template <>
struct is_integral_helper<unsigned int> : true_type
{
};
template <>
struct is_integral_helper<long> : true_type
{
};
template <>
struct is_integral_helper<unsigned long> : true_type
{
};
template <>
struct is_integral_helper<long long> : true_type
{
};
template <>
struct is_integral_helper<unsigned long long> : true_type
{
};

template <typename T>
struct is_floating_point_helper : false_type
{
};

template <>
struct is_floating_point_helper<float> : true_type
{
};
template <>
struct is_floating_point_helper<double> : true_type
{
};
template <>
struct is_floating_point_helper<long double> : true_type
{
};

template <typename T>
struct is_member_pointer_helper : false_type
{
};

template <typename T, typename U>
struct is_member_pointer_helper<T U::*> : true_type
{
};

template <typename T>
struct is_member_function_pointer_helper : false_type
{
};

template <typename T, typename U>
struct is_member_function_pointer_helper<T U::*>
    : bool_constant<!is_const_v<const T> && !is_reference_v<T>>
{
};

} // namespace detail

template <typename T>
struct is_pointer : detail::is_pointer_helper<remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_pointer_v = is_pointer<T>::value;

template <typename T>
struct is_integral : detail::is_integral_helper<remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_integral_v = is_integral<T>::value;

template <typename T>
struct is_floating_point : detail::is_floating_point_helper<remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_floating_point_v = is_floating_point<T>::value;

template <typename T>
struct is_arithmetic
    : bool_constant<is_integral_v<T> || is_floating_point_v<T>>
{
};

template <typename T>
inline constexpr bool is_arithmetic_v = is_arithmetic<T>::value;

template <typename T>
struct is_function : bool_constant<!is_const_v<const T> && !is_reference_v<T>>
{
};

template <typename T>
inline constexpr bool is_function_v = is_function<T>::value;

template <typename T>
struct is_member_pointer : detail::is_member_pointer_helper<remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_member_pointer_v = is_member_pointer<T>::value;

template <typename T>
struct is_member_function_pointer
    : detail::is_member_function_pointer_helper<remove_cv_t<T>>
{
};

template <typename T>
inline constexpr bool is_member_function_pointer_v
    = is_member_function_pointer<T>::value;

template <typename T>
struct is_member_object_pointer
    : bool_constant<is_member_pointer_v<T> && !is_member_function_pointer_v<T>>
{
};

template <typename T>
inline constexpr bool is_member_object_pointer_v
    = is_member_object_pointer<T>::value;

// Compiler-backed type properties and relationships.

template <typename T>
struct is_enum : bool_constant<__is_enum (T)>
{
};

template <typename T>
inline constexpr bool is_enum_v = is_enum<T>::value;

template <typename T>
struct is_union : bool_constant<__is_union (T)>
{
};

template <typename T>
inline constexpr bool is_union_v = is_union<T>::value;

template <typename T>
struct is_class : bool_constant<__is_class (T)>
{
};

template <typename T>
inline constexpr bool is_class_v = is_class<T>::value;

template <typename T>
struct is_empty : bool_constant<__is_empty (T)>
{
};

template <typename T>
inline constexpr bool is_empty_v = is_empty<T>::value;

template <typename Base, typename Derived>
struct is_base_of : bool_constant<__is_base_of (Base, Derived)>
{
};

template <typename Base, typename Derived>
inline constexpr bool is_base_of_v = is_base_of<Base, Derived>::value;

template <typename T>
struct is_trivial : bool_constant<__is_trivial (T)>
{
};

template <typename T>
inline constexpr bool is_trivial_v = is_trivial<T>::value;

template <typename T>
struct is_standard_layout : bool_constant<__is_standard_layout (T)>
{
};

template <typename T>
inline constexpr bool is_standard_layout_v = is_standard_layout<T>::value;

template <typename T>
struct is_pod : bool_constant<__is_pod (T)>
{
};

template <typename T>
inline constexpr bool is_pod_v = is_pod<T>::value;

template <typename T>
struct is_trivially_copyable : bool_constant<__is_trivially_copyable (T)>
{
};

template <typename T>
inline constexpr bool is_trivially_copyable_v
    = is_trivially_copyable<T>::value;

template <typename T>
struct has_unique_object_representations
    : bool_constant<__has_unique_object_representations (remove_cv_t<T>)>
{
};

template <typename T>
inline constexpr bool has_unique_object_representations_v
    = has_unique_object_representations<T>::value;

// Signedness queries and transformations.

namespace detail
{

template <typename T, bool = is_arithmetic_v<T>>
struct is_signed_helper : bool_constant<(T (-1) < T (0))>
{
};

template <typename T>
struct is_signed_helper<T, false> : false_type
{
};

template <typename T, bool = is_arithmetic_v<T>>
struct is_unsigned_helper : bool_constant<(T (0) < T (-1))>
{
};

template <typename T>
struct is_unsigned_helper<T, false> : false_type
{
};

template <typename T, typename U>
struct copy_cv
{
  using type = U;
};

template <typename T, typename U>
struct copy_cv<const T, U>
{
  using type = const U;
};

template <typename T, typename U>
struct copy_cv<volatile T, U>
{
  using type = volatile U;
};

template <typename T, typename U>
struct copy_cv<const volatile T, U>
{
  using type = const volatile U;
};

template <typename T>
struct make_signed_base;

template <>
struct make_signed_base<char>
{
  using type = signed char;
};
template <>
struct make_signed_base<signed char>
{
  using type = signed char;
};
template <>
struct make_signed_base<unsigned char>
{
  using type = signed char;
};
template <>
struct make_signed_base<short>
{
  using type = short;
};
template <>
struct make_signed_base<unsigned short>
{
  using type = short;
};
template <>
struct make_signed_base<int>
{
  using type = int;
};
template <>
struct make_signed_base<unsigned int>
{
  using type = int;
};
template <>
struct make_signed_base<long>
{
  using type = long;
};
template <>
struct make_signed_base<unsigned long>
{
  using type = long;
};
template <>
struct make_signed_base<long long>
{
  using type = long long;
};
template <>
struct make_signed_base<unsigned long long>
{
  using type = long long;
};

template <typename T>
struct make_unsigned_base;

template <>
struct make_unsigned_base<char>
{
  using type = unsigned char;
};
template <>
struct make_unsigned_base<signed char>
{
  using type = unsigned char;
};
template <>
struct make_unsigned_base<unsigned char>
{
  using type = unsigned char;
};
template <>
struct make_unsigned_base<short>
{
  using type = unsigned short;
};
template <>
struct make_unsigned_base<unsigned short>
{
  using type = unsigned short;
};
template <>
struct make_unsigned_base<int>
{
  using type = unsigned int;
};
template <>
struct make_unsigned_base<unsigned int>
{
  using type = unsigned int;
};
template <>
struct make_unsigned_base<long>
{
  using type = unsigned long;
};
template <>
struct make_unsigned_base<unsigned long>
{
  using type = unsigned long;
};
template <>
struct make_unsigned_base<long long>
{
  using type = unsigned long long;
};
template <>
struct make_unsigned_base<unsigned long long>
{
  using type = unsigned long long;
};

} // namespace detail

template <typename T>
struct is_signed : detail::is_signed_helper<T>
{
};

template <typename T>
inline constexpr bool is_signed_v = is_signed<T>::value;

template <typename T>
struct is_unsigned : detail::is_unsigned_helper<T>
{
};

template <typename T>
inline constexpr bool is_unsigned_v = is_unsigned<T>::value;

template <typename T>
struct make_signed
{
  using type
      = typename detail::copy_cv<T, typename detail::make_signed_base<
                                        remove_cv_t<T>>::type>::type;
};

template <typename T>
using make_signed_t = typename make_signed<T>::type;

template <typename T>
struct make_unsigned
{
  using type
      = typename detail::copy_cv<T, typename detail::make_unsigned_base<
                                        remove_cv_t<T>>::type>::type;
};

template <typename T>
using make_unsigned_t = typename make_unsigned<T>::type;

// Constructibility, assignability, and destructibility.

template <typename T, typename... Args>
struct is_constructible : bool_constant<__is_constructible (T, Args...)>
{
};

template <typename T, typename... Args>
inline constexpr bool is_constructible_v = is_constructible<T, Args...>::value;

template <typename T>
struct is_default_constructible : is_constructible<T>
{
};

template <typename T>
inline constexpr bool is_default_constructible_v
    = is_default_constructible<T>::value;

template <typename T>
struct is_copy_constructible
    : is_constructible<T, add_lvalue_reference_t<add_const_t<T>>>
{
};

template <typename T>
inline constexpr bool is_copy_constructible_v
    = is_copy_constructible<T>::value;

template <typename T>
struct is_move_constructible : is_constructible<T, add_rvalue_reference_t<T>>
{
};

template <typename T>
inline constexpr bool is_move_constructible_v
    = is_move_constructible<T>::value;

template <typename T, typename U>
struct is_assignable : bool_constant<__is_assignable (T, U)>
{
};

template <typename T, typename U>
inline constexpr bool is_assignable_v = is_assignable<T, U>::value;

template <typename T>
struct is_copy_assignable
    : is_assignable<add_lvalue_reference_t<T>,
                    add_lvalue_reference_t<add_const_t<T>>>
{
};

template <typename T>
inline constexpr bool is_copy_assignable_v = is_copy_assignable<T>::value;

template <typename T>
struct is_move_assignable
    : is_assignable<add_lvalue_reference_t<T>, add_rvalue_reference_t<T>>
{
};

template <typename T>
inline constexpr bool is_move_assignable_v = is_move_assignable<T>::value;

template <typename T, typename... Args>
struct is_trivially_constructible
    : bool_constant<__is_trivially_constructible (T, Args...)>
{
};

template <typename T, typename... Args>
inline constexpr bool is_trivially_constructible_v
    = is_trivially_constructible<T, Args...>::value;

template <typename T>
struct is_trivially_copy_constructible
    : is_trivially_constructible<T, add_lvalue_reference_t<add_const_t<T>>>
{
};

template <typename T>
inline constexpr bool is_trivially_copy_constructible_v
    = is_trivially_copy_constructible<T>::value;

template <typename T>
struct is_trivially_move_constructible
    : is_trivially_constructible<T, add_rvalue_reference_t<T>>
{
};

template <typename T>
inline constexpr bool is_trivially_move_constructible_v
    = is_trivially_move_constructible<T>::value;

template <typename T, typename U>
struct is_trivially_assignable
    : bool_constant<__is_trivially_assignable (T, U)>
{
};

template <typename T, typename U>
inline constexpr bool is_trivially_assignable_v
    = is_trivially_assignable<T, U>::value;

template <typename T>
struct is_trivially_copy_assignable
    : is_trivially_assignable<add_lvalue_reference_t<T>,
                              add_lvalue_reference_t<add_const_t<T>>>
{
};

template <typename T>
inline constexpr bool is_trivially_copy_assignable_v
    = is_trivially_copy_assignable<T>::value;

template <typename T>
struct is_trivially_move_assignable
    : is_trivially_assignable<add_lvalue_reference_t<T>,
                              add_rvalue_reference_t<T>>
{
};

template <typename T>
inline constexpr bool is_trivially_move_assignable_v
    = is_trivially_move_assignable<T>::value;

namespace detail
{

template <typename T>
concept has_destructor_call = requires (T &x) { x.~T (); };

template <typename T, bool IsRef = is_reference_v<T>,
          bool IsNonObj
          = is_void_v<T> || is_function_v<T> || is_unbounded_array_v<T>>
struct is_destructible_helper
    : bool_constant<has_destructor_call<remove_all_extents_t<T>>>
{
};

template <typename T, bool IsNonObj>
struct is_destructible_helper<T, true, IsNonObj> : true_type
{
};

template <typename T>
struct is_destructible_helper<T, false, true> : false_type
{
};

} // namespace detail

template <typename T>
struct is_destructible : detail::is_destructible_helper<T>
{
};

template <typename T>
inline constexpr bool is_destructible_v = is_destructible<T>::value;

#if defined(__clang__)
template <typename T>
struct is_trivially_destructible
    : bool_constant<__is_trivially_destructible (T)>
{
};
#else
template <typename T>
struct is_trivially_destructible
    : bool_constant<is_reference_v<T>
                    || (is_destructible_v<T> && __has_trivial_destructor (T))>
{
};
#endif

template <typename T>
inline constexpr bool is_trivially_destructible_v
    = is_trivially_destructible<T>::value;

template <typename T>
struct has_virtual_destructor : bool_constant<__has_virtual_destructor (T)>
{
};

template <typename T>
inline constexpr bool has_virtual_destructor_v
    = has_virtual_destructor<T>::value;

template <typename T, typename... Args>
struct is_nothrow_constructible
    : bool_constant<__is_nothrow_constructible (T, Args...)>
{
};

template <typename T, typename... Args>
inline constexpr bool is_nothrow_constructible_v
    = is_nothrow_constructible<T, Args...>::value;

template <typename T>
struct is_nothrow_move_constructible
    : is_nothrow_constructible<T, add_rvalue_reference_t<T>>
{
};

template <typename T>
inline constexpr bool is_nothrow_move_constructible_v
    = is_nothrow_move_constructible<T>::value;

template <typename T, typename U>
struct is_nothrow_assignable : bool_constant<__is_nothrow_assignable (T, U)>
{
};

template <typename T, typename U>
inline constexpr bool is_nothrow_assignable_v
    = is_nothrow_assignable<T, U>::value;

template <typename T>
struct is_nothrow_move_assignable
    : is_nothrow_assignable<add_lvalue_reference_t<T>,
                            add_rvalue_reference_t<T>>
{
};

template <typename T>
inline constexpr bool is_nothrow_move_assignable_v
    = is_nothrow_move_assignable<T>::value;

// Decay and underlying_type.

template <typename T>
struct decay
{
private:
  using u = remove_reference_t<T>;

public:
  using type = conditional_t<
      is_array_v<u>, add_pointer_t<remove_extent_t<u>>,
      conditional_t<is_function_v<u>, add_pointer_t<u>, remove_cv_t<u>>>;
};

template <typename T>
using decay_t = typename decay<T>::type;

template <typename T, bool = is_enum_v<T>>
struct underlying_type
{
};

template <typename T>
struct underlying_type<T, true>
{
  using type = __underlying_type (T);
};

template <typename T>
using underlying_type_t = typename underlying_type<T>::type;

// Invocability (supports functions, function pointers, and functors).

namespace detail
{

template <typename F, typename... Args>
auto
invoke_expr (F &&f, Args &&...args)
    -> decltype (static_cast<F &&> (f) (static_cast<Args &&> (args)...));

template <typename, typename F, typename... Args>
struct invoke_result_impl
{
};

template <typename F, typename... Args>
struct invoke_result_impl<
    void_t<decltype (invoke_expr (declval<F> (), declval<Args> ()...))>, F,
    Args...>
{
  using type = decltype (invoke_expr (declval<F> (), declval<Args> ()...));
};

template <typename From, typename To>
auto test_convertible (To) -> true_type;

template <typename From, typename To, typename = void>
struct is_convertible_to : false_type
{
};

template <typename From, typename To>
struct is_convertible_to<
    From, To, void_t<decltype (test_convertible<From, To> (declval<From> ()))>>
    : true_type
{
};

template <typename R, typename Result, typename = void>
struct is_invocable_r_check : false_type
{
};

template <typename R, typename Result>
struct is_invocable_r_check<
    R, Result,
    enable_if_t<is_void_v<R> || is_convertible_to<Result, R>::value>>
    : true_type
{
};

} // namespace detail

template <typename F, typename... Args>
struct invoke_result : detail::invoke_result_impl<void, F, Args...>
{
};

template <typename From, typename To>
struct is_convertible : detail::is_convertible_to<From, To>
{
};

template <typename From, typename To>
inline constexpr bool is_convertible_v = is_convertible<From, To>::value;

template <typename F, typename... Args>
using invoke_result_t = typename invoke_result<F, Args...>::type;

template <typename F, typename... Args>
struct is_invocable : false_type
{
};

template <typename F, typename... Args>
requires requires { typename invoke_result<F, Args...>::type; }
struct is_invocable<F, Args...> : true_type
{
};

template <typename F, typename... Args>
inline constexpr bool is_invocable_v = is_invocable<F, Args...>::value;

template <typename R, typename F, typename... Args>
struct is_invocable_r : false_type
{
};

template <typename R, typename F, typename... Args>
requires requires { typename invoke_result<F, Args...>::type; }
struct is_invocable_r<R, F, Args...>
    : detail::is_invocable_r_check<R, typename invoke_result<F, Args...>::type>
{
};

template <typename R, typename F, typename... Args>
inline constexpr bool is_invocable_r_v = is_invocable_r<R, F, Args...>::value;

[[nodiscard]] constexpr bool
is_constant_evaluated () noexcept
{
  return __builtin_is_constant_evaluated ();
}

namespace detail
{

template <typename T, bool = is_enum_v<T>>
struct is_scoped_enum_impl : false_type
{
};

template <typename T>
struct is_scoped_enum_impl<T, true>
    : bool_constant<!is_convertible_v<T, underlying_type_t<T>>>
{
};

} // namespace detail

template <typename T>
struct is_scoped_enum : detail::is_scoped_enum_impl<T>
{
};

template <typename T>
inline constexpr bool is_scoped_enum_v = is_scoped_enum<T>::value;

} // namespace ktl

#endif // KTL_TYPE_TRAITS_H
