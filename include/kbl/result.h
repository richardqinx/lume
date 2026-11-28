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
// Exception-free, allocation-free result<T, E> vocabulary type.

#ifndef KBL_RESULT_H
#define KBL_RESULT_H

#include <ktl/concepts.h>
#include <ktl/declval.h>
#include <ktl/functional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <lume/new.h>

namespace kbl
{

struct failed
{
  constexpr bool operator== (const failed &) const noexcept = default;
};

template <typename...>
class success;

template <>
class success<>
{
public:
  constexpr success () noexcept = default;
  constexpr success (const success &) noexcept = default;
  constexpr success (success &&) noexcept = default;
  constexpr success &operator= (const success &) noexcept = default;
  constexpr success &operator= (success &&) noexcept = default;
};

template <typename T>
class success<T>
{
public:
  using value_type = T;

  template <typename... Args>
    requires ktl::is_constructible_v<T, Args...>
  explicit constexpr success (Args &&...args) noexcept (
      ktl::is_nothrow_constructible_v<T, Args...>)
      : m_value (ktl::forward<Args> (args)...)
  {
  }

  constexpr success (const success &) = default;
  constexpr success (success &&) = default;
  constexpr success &operator= (const success &) = default;
  constexpr success &operator= (success &&) = default;

private:
  template <typename, typename>
  friend class result;

  T m_value;
};

success () -> success<>;

template <typename T>
success (T) -> success<T>;

[[nodiscard]] constexpr success<>
ok () noexcept
{
  return success<>{};
}

template <typename T>
[[nodiscard]] constexpr success<ktl::decay_t<T>>
ok (T &&value) noexcept (ktl::is_nothrow_constructible_v<ktl::decay_t<T>, T>)
{
  return success<ktl::decay_t<T>> (ktl::forward<T> (value));
}

template <typename E>
class error
{
public:
  using error_type = E;

  template <typename... Args>
    requires ktl::is_constructible_v<E, Args...>
  explicit constexpr error (Args &&...args) noexcept (
      ktl::is_nothrow_constructible_v<E, Args...>)
      : m_value (ktl::forward<Args> (args)...)
  {
  }

  constexpr error (const error &) = default;
  constexpr error (error &&) = default;
  constexpr error &operator= (const error &) = default;
  constexpr error &operator= (error &&) = default;

private:
  template <typename, typename>
  friend class result;

  E m_value;
};

template <typename E>
error (E) -> error<E>;

template <typename E>
[[nodiscard]] constexpr error<ktl::decay_t<E>>
as_error (E &&value) noexcept (
    ktl::is_nothrow_constructible_v<ktl::decay_t<E>, E>)
{
  return error<ktl::decay_t<E>> (ktl::forward<E> (value));
}

template <typename T, typename E = failed>
class result;

namespace detail
{

enum class result_state : unsigned char
{
  EMPTY = 0,
  VALUE,
  ERROR,
};

template <typename T>
inline constexpr bool is_success_v = false;

template <typename... Ts>
inline constexpr bool is_success_v<success<Ts...>> = true;

template <typename T>
inline constexpr bool is_error_v = false;

template <typename E>
inline constexpr bool is_error_v<error<E>> = true;

// Detects kbl::result<T, E> and any class derived from it (e.g. lx::result).
template <typename T>
struct is_result_helper
{
  template <typename U, typename F>
  static constexpr ktl::true_type match (const result<U, F> &);
  static constexpr ktl::false_type match (...);

  static constexpr bool value
      = decltype (match (ktl::declval<const T &> ()))::value;
};

template <>
struct is_result_helper<void>
{
  static constexpr bool value = false;
};

template <typename T>
inline constexpr bool is_result_v
    = is_result_helper<ktl::remove_cvref_t<T>>::value;

template <typename T>
inline constexpr bool is_result_or_tag_v
    = is_result_v<T> || is_success_v<ktl::remove_cvref_t<T>>
      || is_error_v<ktl::remove_cvref_t<T>>
      || ktl::is_same_v<ktl::remove_cvref_t<T>, failed>;

template <typename T>
constexpr decltype (auto)
result_arrow (T &val) noexcept
{
  if constexpr (ktl::is_pointer_v<T>)
    {
      return val;
    }
  else if constexpr (requires { val.operator-> (); })
    {
      return val;
    }
  else
    {
      return &val;
    }
}

template <typename T>
constexpr decltype (auto)
result_arrow (const T &val) noexcept
{
  if constexpr (ktl::is_pointer_v<T>)
    {
      return val;
    }
  else if constexpr (requires { val.operator-> (); })
    {
      return val;
    }
  else
    {
      return &val;
    }
}

} // namespace detail

template <typename T, typename E>
class [[nodiscard]] result
{
  static_assert (!ktl::is_reference_v<T>,
                 "kbl::result<T&, E> is unsupported");
  static_assert (!ktl::is_reference_v<E>,
                 "kbl::result<T, E&> is unsupported");
  static_assert (!detail::is_success_v<ktl::decay_t<E>>,
                 "kbl::success may not be used as the error type");
  static_assert (!ktl::is_same_v<failed, ktl::decay_t<T>>,
                 "kbl::failed may not be used as the value type");

public:
  using value_type = T;
  using error_type = E;

  template <typename... Args>
    requires ktl::is_constructible_v<T, Args...>
  explicit constexpr result (ktl::in_place_t, success<>,
                             Args &&...args) noexcept (
      ktl::is_nothrow_constructible_v<T, Args...>)
      : m_value (ktl::forward<Args> (args)...),
        m_state (detail::result_state::VALUE)
  {
  }

  template <typename U>
    requires ktl::is_constructible_v<T, U &&>
  constexpr result (success<U> value) noexcept (
      ktl::is_nothrow_constructible_v<T, U &&>)
      : m_value (ktl::move (value.m_value)),
        m_state (detail::result_state::VALUE)
  {
  }

  template <typename F>
    requires ktl::is_constructible_v<E, F &&>
  constexpr result (error<F> failure) noexcept (
      ktl::is_nothrow_constructible_v<E, F &&>)
      : m_error (ktl::move (failure.m_value)),
        m_state (detail::result_state::ERROR)
  {
  }

  constexpr result (failed) noexcept
    requires ktl::is_same_v<E, failed>
      : m_error (), m_state (detail::result_state::ERROR)
  {
  }

  // Converting constructor from compatible kbl::result<U, F>.
  template <typename U, typename F>
    requires (!ktl::is_same_v<result, result<U, F>>
              && ktl::is_constructible_v<T, U &&>
              && ktl::is_constructible_v<E, F &&>)
  constexpr result (result<U, F> other) noexcept (
      ktl::is_nothrow_constructible_v<T, U &&>
      && ktl::is_nothrow_constructible_v<E, F &&>)
      : m_dummy (0), m_state (other.m_state)
  {
    convert_construct (ktl::move (other));
  }

  constexpr result (const result &)
    requires (ktl::is_trivially_copy_constructible_v<T>
              && ktl::is_trivially_copy_constructible_v<E>)
  = default;

  constexpr result (const result &other)
    requires (ktl::is_copy_constructible_v<T>
              && ktl::is_copy_constructible_v<E>
              && !(ktl::is_trivially_copy_constructible_v<T>
                   && ktl::is_trivially_copy_constructible_v<E>))
      : m_dummy (0), m_state (other.m_state)
  {
    copy_construct (other);
  }

  constexpr result (result &&) noexcept
    requires (ktl::is_trivially_move_constructible_v<T>
              && ktl::is_trivially_move_constructible_v<E>)
  = default;

  constexpr result (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<T>
      && ktl::is_nothrow_move_constructible_v<E>)
    requires (ktl::is_move_constructible_v<T>
              && ktl::is_move_constructible_v<E>
              && !(ktl::is_trivially_move_constructible_v<T>
                   && ktl::is_trivially_move_constructible_v<E>))
      : m_dummy (0), m_state (other.m_state)
  {
    move_construct (other);
  }

  constexpr ~result ()
    requires (ktl::is_trivially_destructible_v<T>
              && ktl::is_trivially_destructible_v<E>)
  = default;

  constexpr ~result ()
    requires (!(ktl::is_trivially_destructible_v<T>
                && ktl::is_trivially_destructible_v<E>))
  {
    destroy ();
  }

  constexpr result &operator= (const result &)
    requires (ktl::is_trivially_copy_constructible_v<T>
              && ktl::is_trivially_copy_constructible_v<E>
              && ktl::is_trivially_copy_assignable_v<T>
              && ktl::is_trivially_copy_assignable_v<E>
              && ktl::is_trivially_destructible_v<T>
              && ktl::is_trivially_destructible_v<E>)
  = default;

  constexpr result &
  operator= (const result &other)
    requires (ktl::is_copy_constructible_v<T>
              && ktl::is_copy_constructible_v<E>
              && !(ktl::is_trivially_copy_constructible_v<T>
                   && ktl::is_trivially_copy_constructible_v<E>
                   && ktl::is_trivially_copy_assignable_v<T>
                   && ktl::is_trivially_copy_assignable_v<E>
                   && ktl::is_trivially_destructible_v<T>
                   && ktl::is_trivially_destructible_v<E>))
  {
    if (this == &other)
      {
        return *this;
      }
    assign_copy (other);
    return *this;
  }

  constexpr result &operator= (result &&) noexcept
    requires (ktl::is_trivially_move_constructible_v<T>
              && ktl::is_trivially_move_constructible_v<E>
              && ktl::is_trivially_move_assignable_v<T>
              && ktl::is_trivially_move_assignable_v<E>
              && ktl::is_trivially_destructible_v<T>
              && ktl::is_trivially_destructible_v<E>)
  = default;

  constexpr result &
  operator= (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<T>
      && ktl::is_nothrow_move_constructible_v<E>
      && (!ktl::is_move_assignable_v<T>
          || ktl::is_nothrow_move_assignable_v<T>)
      && (!ktl::is_move_assignable_v<E>
          || ktl::is_nothrow_move_assignable_v<E>))
    requires (ktl::is_move_constructible_v<T>
              && ktl::is_move_constructible_v<E>
              && !(ktl::is_trivially_move_constructible_v<T>
                   && ktl::is_trivially_move_constructible_v<E>
                   && ktl::is_trivially_move_assignable_v<T>
                   && ktl::is_trivially_move_assignable_v<E>
                   && ktl::is_trivially_destructible_v<T>
                   && ktl::is_trivially_destructible_v<E>))
  {
    if (this == &other)
      {
        return *this;
      }
    assign_move (other);
    return *this;
  }

  [[nodiscard]] constexpr bool
  is_ok () const noexcept
  {
    return m_state == detail::result_state::VALUE;
  }

  [[nodiscard]] constexpr bool
  is_error () const noexcept
  {
    return m_state == detail::result_state::ERROR;
  }

  [[nodiscard]] constexpr T &
  value () & noexcept
  {
    LX_ASSERT_MSG (is_ok (), "kbl::result: value() called without a value");
    return m_value;
  }

  [[nodiscard]] constexpr const T &
  value () const & noexcept
  {
    LX_ASSERT_MSG (is_ok (), "kbl::result: value() called without a value");
    return m_value;
  }

  [[nodiscard]] constexpr T &&
  value () && noexcept
  {
    LX_ASSERT_MSG (is_ok (), "kbl::result: value() called without a value");
    return ktl::move (m_value);
  }

  [[nodiscard]] constexpr const T &&
  value () const && noexcept
  {
    LX_ASSERT_MSG (is_ok (), "kbl::result: value() called without a value");
    return ktl::move (m_value);
  }

  [[nodiscard]] constexpr E &
  error_value () & noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: error_value() called without an error");
    return m_error;
  }

  [[nodiscard]] constexpr const E &
  error_value () const & noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: error_value() called without an error");
    return m_error;
  }

  [[nodiscard]] constexpr E &&
  error_value () && noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: error_value() called without an error");
    return ktl::move (m_error);
  }

  [[nodiscard]] constexpr const E &&
  error_value () const && noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: error_value() called without an error");
    return ktl::move (m_error);
  }

  [[nodiscard]] constexpr success<T>
  take_value () noexcept (ktl::is_nothrow_move_constructible_v<T>)
  {
    LX_ASSERT_MSG (is_ok (),
                   "kbl::result: take_value() called without a value");
    return success<T> (ktl::move (m_value));
  }

  [[nodiscard]] constexpr error<E>
  take_error () noexcept (ktl::is_nothrow_move_constructible_v<E>)
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: take_error() called without an error");
    return error<E> (ktl::move (m_error));
  }

  template <typename U>
    requires ktl::is_constructible_v<T, U>
  [[nodiscard]] constexpr T
  value_or (U &&default_value) const &
  {
    if (is_ok ())
      {
        return m_value;
      }
    return static_cast<T> (ktl::forward<U> (default_value));
  }

  template <typename U>
    requires ktl::is_constructible_v<T, U>
  [[nodiscard]] constexpr T
  value_or (U &&default_value) &&
  {
    if (is_ok ())
      {
        return ktl::move (m_value);
      }
    return static_cast<T> (ktl::forward<U> (default_value));
  }

  [[nodiscard]] constexpr decltype (auto)
  operator-> () noexcept
  {
    return detail::result_arrow (value ());
  }

  [[nodiscard]] constexpr decltype (auto)
  operator-> () const noexcept
  {
    return detail::result_arrow (value ());
  }

  [[nodiscard]] constexpr T &
  operator* () & noexcept
  {
    return value ();
  }

  [[nodiscard]] constexpr const T &
  operator* () const & noexcept
  {
    return value ();
  }

  [[nodiscard]] constexpr T &&
  operator* () && noexcept
  {
    return ktl::move (*this).value ();
  }

  [[nodiscard]] constexpr const T &&
  operator* () const && noexcept
  {
    return ktl::move (*this).value ();
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (
      Fn &&fn) & -> result<T, ktl::decay_t<ktl::invoke_result_t<Fn, E &>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, E &>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), error_value ()));
      }
    return success<T> (value ());
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (
      Fn &&fn) && -> result<T, ktl::decay_t<ktl::invoke_result_t<Fn, E &&>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, E &&>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), ktl::move (error_value ())));
      }
    return take_value ();
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (Fn &&fn)
      const & -> result<T, ktl::decay_t<ktl::invoke_result_t<Fn, const E &>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, const E &>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), error_value ()));
      }
    return success<T> (value ());
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (Fn &&fn)
      const && -> result<T, ktl::decay_t<ktl::invoke_result_t<Fn, const E &&>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, const E &&>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), ktl::move (error_value ())));
      }
    return success<T> (value ());
  }

  template <typename F>
    requires (ktl::is_class_v<E>
              && requires (E &lhs, F &&rhs) { lhs += ktl::forward<F> (rhs); })
  constexpr result &
  operator+= (error<F> failure)
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: operator+= called without an error");
    m_error += ktl::move (failure.m_value);
    return *this;
  }

  constexpr void
  swap (result &other) noexcept (ktl::is_nothrow_move_constructible_v<result>
                                 && ktl::is_nothrow_move_assignable_v<result>)
  {
    if (this == &other)
      {
        return;
      }
    result temporary (ktl::move (*this));
    *this = ktl::move (other);
    other = ktl::move (temporary);
  }

protected:
  // Default construction into EMPTY state is restricted to derived types.
  constexpr result () noexcept
      : m_dummy (0), m_state (detail::result_state::EMPTY)
  {
  }

  constexpr void
  reset () noexcept
  {
    destroy ();
    m_dummy = 0;
    m_state = detail::result_state::EMPTY;
  }

private:
  template <typename, typename>
  friend class result;

  constexpr void
  destroy () noexcept
  {
    if (m_state == detail::result_state::VALUE)
      {
        if constexpr (!ktl::is_trivially_destructible_v<T>)
          {
            m_value.~T ();
          }
      }
    else if (m_state == detail::result_state::ERROR)
      {
        if constexpr (!ktl::is_trivially_destructible_v<E>)
          {
            m_error.~E ();
          }
      }
  }

  constexpr void
  copy_construct (const result &other)
  {
    if (other.m_state == detail::result_state::VALUE)
      {
        ::new (static_cast<void *> (&m_value)) T (other.m_value);
      }
    else if (other.m_state == detail::result_state::ERROR)
      {
        ::new (static_cast<void *> (&m_error)) E (other.m_error);
      }
  }

  constexpr void
  move_construct (result &other)
  {
    if (other.m_state == detail::result_state::VALUE)
      {
        ::new (static_cast<void *> (&m_value)) T (ktl::move (other.m_value));
      }
    else if (other.m_state == detail::result_state::ERROR)
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
  }

  template <typename U, typename F>
  constexpr void
  convert_construct (result<U, F> &&other)
  {
    if (other.m_state == detail::result_state::VALUE)
      {
        ::new (static_cast<void *> (&m_value)) T (ktl::move (other.m_value));
      }
    else if (other.m_state == detail::result_state::ERROR)
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
  }

  constexpr void
  assign_copy (const result &other)
  {
    if (m_state == other.m_state)
      {
        if (m_state == detail::result_state::VALUE)
          {
            if constexpr (ktl::is_copy_assignable_v<T>)
              {
                m_value = other.m_value;
                return;
              }
          }
        else if (m_state == detail::result_state::ERROR)
          {
            if constexpr (ktl::is_copy_assignable_v<E>)
              {
                m_error = other.m_error;
                return;
              }
          }
        else
          {
            return;
          }
      }
    destroy ();
    m_state = other.m_state;
    copy_construct (other);
  }

  constexpr void
  assign_move (result &other)
  {
    if (m_state == other.m_state)
      {
        if (m_state == detail::result_state::VALUE)
          {
            if constexpr (ktl::is_move_assignable_v<T>)
              {
                m_value = ktl::move (other.m_value);
                return;
              }
          }
        else if (m_state == detail::result_state::ERROR)
          {
            if constexpr (ktl::is_move_assignable_v<E>)
              {
                m_error = ktl::move (other.m_error);
                return;
              }
          }
        else
          {
            return;
          }
      }
    destroy ();
    m_state = other.m_state;
    move_construct (other);
  }

  union
  {
    unsigned char m_dummy;
    T m_value;
    E m_error;
  };
  detail::result_state m_state;
};

template <typename E>
class [[nodiscard]] result<void, E>
{
  static_assert (!ktl::is_reference_v<E>,
                 "kbl::result<void, E&> is unsupported");
  static_assert (!detail::is_success_v<ktl::decay_t<E>>,
                 "kbl::success may not be used as the error type");

public:
  using value_type = void;
  using error_type = E;

  constexpr result (success<>) noexcept
      : m_dummy (0), m_state (detail::result_state::VALUE)
  {
  }

  template <typename F>
    requires ktl::is_constructible_v<E, F &&>
  constexpr result (error<F> failure) noexcept (
      ktl::is_nothrow_constructible_v<E, F &&>)
      : m_error (ktl::move (failure.m_value)),
        m_state (detail::result_state::ERROR)
  {
  }

  constexpr result (failed) noexcept
    requires ktl::is_same_v<E, failed>
      : m_error (), m_state (detail::result_state::ERROR)
  {
  }

  template <typename F>
    requires (!ktl::is_same_v<E, F> && ktl::is_constructible_v<E, F &&>)
  constexpr result (result<void, F> other) noexcept (
      ktl::is_nothrow_constructible_v<E, F &&>)
      : m_dummy (0), m_state (other.m_state)
  {
    if (other.is_error ())
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
  }

  constexpr result (const result &)
    requires ktl::is_trivially_copy_constructible_v<E>
  = default;

  constexpr result (const result &other)
    requires (ktl::is_copy_constructible_v<E>
              && !ktl::is_trivially_copy_constructible_v<E>)
      : m_dummy (0), m_state (other.m_state)
  {
    if (other.is_error ())
      {
        ::new (static_cast<void *> (&m_error)) E (other.m_error);
      }
  }

  constexpr result (result &&) noexcept
    requires ktl::is_trivially_move_constructible_v<E>
  = default;

  constexpr result (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<E>)
    requires (ktl::is_move_constructible_v<E>
              && !ktl::is_trivially_move_constructible_v<E>)
      : m_dummy (0), m_state (other.m_state)
  {
    if (other.is_error ())
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
  }

  constexpr ~result ()
    requires ktl::is_trivially_destructible_v<E>
  = default;

  constexpr ~result ()
    requires (!ktl::is_trivially_destructible_v<E>)
  {
    destroy ();
  }

  constexpr result &operator= (const result &)
    requires (ktl::is_trivially_copy_constructible_v<E>
              && ktl::is_trivially_copy_assignable_v<E>
              && ktl::is_trivially_destructible_v<E>)
  = default;

  constexpr result &
  operator= (const result &other)
    requires (ktl::is_copy_constructible_v<E>
              && !(ktl::is_trivially_copy_constructible_v<E>
                   && ktl::is_trivially_copy_assignable_v<E>
                   && ktl::is_trivially_destructible_v<E>))
  {
    if (this == &other)
      {
        return *this;
      }
    if (m_state == other.m_state)
      {
        if (m_state == detail::result_state::ERROR)
          {
            if constexpr (ktl::is_copy_assignable_v<E>)
              {
                m_error = other.m_error;
                return *this;
              }
          }
        else
          {
            return *this;
          }
      }
    destroy ();
    m_state = other.m_state;
    if (other.is_error ())
      {
        ::new (static_cast<void *> (&m_error)) E (other.m_error);
      }
    return *this;
  }

  constexpr result &operator= (result &&) noexcept
    requires (ktl::is_trivially_move_constructible_v<E>
              && ktl::is_trivially_move_assignable_v<E>
              && ktl::is_trivially_destructible_v<E>)
  = default;

  constexpr result &
  operator= (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<E>
      && (!ktl::is_move_assignable_v<E>
          || ktl::is_nothrow_move_assignable_v<E>))
    requires (ktl::is_move_constructible_v<E>
              && !(ktl::is_trivially_move_constructible_v<E>
                   && ktl::is_trivially_move_assignable_v<E>
                   && ktl::is_trivially_destructible_v<E>))
  {
    if (this == &other)
      {
        return *this;
      }
    if (m_state == other.m_state)
      {
        if (m_state == detail::result_state::ERROR)
          {
            if constexpr (ktl::is_move_assignable_v<E>)
              {
                m_error = ktl::move (other.m_error);
                return *this;
              }
          }
        else
          {
            return *this;
          }
      }
    destroy ();
    m_state = other.m_state;
    if (other.is_error ())
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
    return *this;
  }

  [[nodiscard]] constexpr bool
  is_ok () const noexcept
  {
    return m_state == detail::result_state::VALUE;
  }

  [[nodiscard]] constexpr bool
  is_error () const noexcept
  {
    return m_state == detail::result_state::ERROR;
  }

  [[nodiscard]] constexpr E &
  error_value () & noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: error_value() called without an error");
    return m_error;
  }

  [[nodiscard]] constexpr const E &
  error_value () const & noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: error_value() called without an error");
    return m_error;
  }

  [[nodiscard]] constexpr E &&
  error_value () && noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: error_value() called without an error");
    return ktl::move (m_error);
  }

  [[nodiscard]] constexpr const E &&
  error_value () const && noexcept
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: error_value() called without an error");
    return ktl::move (m_error);
  }

  [[nodiscard]] constexpr error<E>
  take_error () noexcept (ktl::is_nothrow_move_constructible_v<E>)
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: take_error() called without an error");
    return error<E> (ktl::move (m_error));
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (
      Fn &&fn) & -> result<void, ktl::decay_t<ktl::invoke_result_t<Fn, E &>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, E &>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), error_value ()));
      }
    return success<>{};
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (
      Fn &&fn) && -> result<void, ktl::decay_t<ktl::invoke_result_t<Fn, E &&>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, E &&>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), ktl::move (error_value ())));
      }
    return success<>{};
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (Fn &&fn)
      const & -> result<void,
                        ktl::decay_t<ktl::invoke_result_t<Fn, const E &>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, const E &>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), error_value ()));
      }
    return success<>{};
  }

  template <typename Fn>
  [[nodiscard]] constexpr auto
  map_error (Fn &&fn)
      const && -> result<void,
                         ktl::decay_t<ktl::invoke_result_t<Fn, const E &&>>>
  {
    using mapped = ktl::decay_t<ktl::invoke_result_t<Fn, const E &&>>;
    if (is_error ())
      {
        return error<mapped> (
            ktl::invoke (ktl::forward<Fn> (fn), ktl::move (error_value ())));
      }
    return success<>{};
  }

  template <typename F>
    requires (ktl::is_class_v<E>
              && requires (E &lhs, F &&rhs) { lhs += ktl::forward<F> (rhs); })
  constexpr result &
  operator+= (error<F> failure)
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: operator+= called without an error");
    m_error += ktl::move (failure.m_value);
    return *this;
  }

  constexpr void
  swap (result &other) noexcept (ktl::is_nothrow_move_constructible_v<result>
                                 && ktl::is_nothrow_move_assignable_v<result>)
  {
    if (this == &other)
      {
        return;
      }
    result temporary (ktl::move (*this));
    *this = ktl::move (other);
    other = ktl::move (temporary);
  }

protected:
  constexpr result () noexcept
      : m_dummy (0), m_state (detail::result_state::EMPTY)
  {
  }

  constexpr void
  reset () noexcept
  {
    destroy ();
    m_dummy = 0;
    m_state = detail::result_state::EMPTY;
  }

private:
  template <typename, typename>
  friend class result;

  constexpr void
  destroy () noexcept
  {
    if (m_state == detail::result_state::ERROR)
      {
        if constexpr (!ktl::is_trivially_destructible_v<E>)
          {
            m_error.~E ();
          }
      }
  }

  union
  {
    unsigned char m_dummy;
    E m_error;
  };
  detail::result_state m_state;
};

template <typename T, typename E>
constexpr void
swap (result<T, E> &lhs,
      result<T, E> &rhs) noexcept (noexcept (lhs.swap (rhs)))
{
  lhs.swap (rhs);
}

// Relational operators (C++23 synthesizes != and reversed == automatically).

template <typename T, typename E>
[[nodiscard]] constexpr bool
operator== (const result<T, E> &lhs, success<>) noexcept
{
  return lhs.is_ok ();
}

template <typename T, typename E>
[[nodiscard]] constexpr bool
operator== (const result<T, E> &lhs, failed) noexcept
{
  return lhs.is_error ();
}

template <typename T, typename E, typename U, typename F>
  requires (!ktl::is_void_v<T> && !ktl::is_void_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs == rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator== (const result<T, E> &lhs, const result<U, F> &rhs)
{
  return lhs.is_ok () == rhs.is_ok ()
         && (!lhs.is_ok () || lhs.value () == rhs.value ());
}

template <typename E, typename F>
[[nodiscard]] constexpr bool
operator== (const result<void, E> &lhs, const result<void, F> &rhs) noexcept
{
  return lhs.is_ok () == rhs.is_ok ();
}

template <typename T, typename E, typename U, typename F>
  requires (!ktl::is_void_v<T> && !ktl::is_void_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs < rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator< (const result<T, E> &lhs, const result<U, F> &rhs)
{
  return rhs.is_ok () && (!lhs.is_ok () || lhs.value () < rhs.value ());
}

template <typename T, typename E, typename U, typename F>
  requires (!ktl::is_void_v<T> && !ktl::is_void_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs > rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator> (const result<T, E> &lhs, const result<U, F> &rhs)
{
  return lhs.is_ok () && (!rhs.is_ok () || lhs.value () > rhs.value ());
}

template <typename T, typename E, typename U, typename F>
  requires (!ktl::is_void_v<T> && !ktl::is_void_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs <= rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator<= (const result<T, E> &lhs, const result<U, F> &rhs)
{
  return !lhs.is_ok () || (rhs.is_ok () && lhs.value () <= rhs.value ());
}

template <typename T, typename E, typename U, typename F>
  requires (!ktl::is_void_v<T> && !ktl::is_void_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs >= rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator>= (const result<T, E> &lhs, const result<U, F> &rhs)
{
  return !rhs.is_ok () || (lhs.is_ok () && lhs.value () >= rhs.value ());
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs == rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator== (const result<T, E> &lhs, const U &rhs)
{
  return lhs.is_ok () && lhs.value () == rhs;
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs < rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator< (const result<T, E> &lhs, const U &rhs)
{
  return !lhs.is_ok () || lhs.value () < rhs;
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const U &lhs, const T &rhs) {
                 { lhs < rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator< (const U &lhs, const result<T, E> &rhs)
{
  return rhs.is_ok () && lhs < rhs.value ();
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs > rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator> (const result<T, E> &lhs, const U &rhs)
{
  return lhs.is_ok () && lhs.value () > rhs;
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const U &lhs, const T &rhs) {
                 { lhs > rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator> (const U &lhs, const result<T, E> &rhs)
{
  return !rhs.is_ok () || lhs > rhs.value ();
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs <= rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator<= (const result<T, E> &lhs, const U &rhs)
{
  return !lhs.is_ok () || lhs.value () <= rhs;
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const U &lhs, const T &rhs) {
                 { lhs <= rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator<= (const U &lhs, const result<T, E> &rhs)
{
  return rhs.is_ok () && lhs <= rhs.value ();
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const T &lhs, const U &rhs) {
                 { lhs >= rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator>= (const result<T, E> &lhs, const U &rhs)
{
  return lhs.is_ok () && lhs.value () >= rhs;
}

template <typename T, typename E, typename U>
  requires (!ktl::is_void_v<T> && !detail::is_result_or_tag_v<U>
            && requires (const U &lhs, const T &rhs) {
                 { lhs >= rhs } -> ktl::convertible_to<bool>;
               })
[[nodiscard]] constexpr bool
operator>= (const U &lhs, const result<T, E> &rhs)
{
  return !rhs.is_ok () || lhs >= rhs.value ();
}

} // namespace kbl

#endif // KBL_RESULT_H
