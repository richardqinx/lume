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
#include <ktl/new.h>

namespace kbl
{

// General-purpose result vocabulary for returning an error or zero/one success
// values without allocating a separate control block.  The template spelling
// is result<T, E>; use result<void, E> when success carries no value.
//
// Construct a result through an unambiguous success/error tag:
//
//   kbl::success (value)      // Success for result<T, E>.
//   kbl::ok (value)           // Same, with a deduced stored value type.
//   kbl::success ()           // Valueless success for result<void, E>.
//   kbl::ok ()                // Same valueless success tag.
//   kbl::error (error_value)  // Failure with a deduced error type.
//   kbl::as_error (value)     // Equivalent error-tag convenience function.
//   kbl::failed ()            // Failure when E is kbl::failed.
//
// For a normal result, is_ok/is_error inspect its state.  value_or chooses the
// success value or a fallback; map_error transforms only the error while
// forwarding the success value.  Neither needs a known success/error state.
//
// Accessors that require success assert unless is_ok () is true:
//   value (), operator*, operator->, and take_value ().
// Accessors that require failure assert unless is_error () is true:
//   error_value (), take_error (), and error augmentation with operator+=.
//
// Reference-qualified accessors preserve value category and constness.
// take_value/take_error return movable tags to propagate into another result;
// they leave the source's state unchanged, with a possibly moved-from payload.
// Default construction/reset into EMPTY are protected facilities for derived
// types, not a third publicly constructible outcome.

// Failure without an error payload.  For example:
//
//   kbl::result<void> contains (const char *string, const char *needle)
//   {
//     if (string == nullptr || needle == nullptr
//         || strstr (string, needle) == nullptr)
//       {
//         return kbl::failed ();
//       }
//     return kbl::ok ();
//   }
struct failed
{
  constexpr bool operator== (const failed &) const noexcept = default;
};

// Tag family for success with zero or one value; error values always use
// a separate error<E> family so identical value/error types stay unambiguous.
template <typename...> class success;

// Valueless success tag, returned by ok () for result<void, E>.
template <> class success<>
{
public:
  constexpr success () noexcept = default;
  constexpr success (const success &) noexcept = default;
  constexpr success (success &&) noexcept = default;
  constexpr success &operator= (const success &) noexcept = default;
  constexpr success &operator= (success &&) noexcept = default;
};

// Success carrying T.  A result<U, E> can consume success<T> when U can be
// constructed from T.  The tag has T's copy/move capabilities.
template <typename T> class success<T>
{
public:
  using value_type = T;

  // Forward the arguments directly into the held success value.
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
  template <typename, typename> friend class result;

  T m_value;
};

// C++23 deduction guides cover zero-argument and single-value success tags.
success () -> success<>;

template <typename T> success (T) -> success<T>;

// Convenience overload for success with no value.
[[nodiscard]] constexpr success<>
ok () noexcept
{
  return success<>{};
}

// Construct a deduced success tag.  For example, returning a borrowed view:
//
//   kbl::result<ktl::string_view, ktl::string_view>
//   checked_view (const char *string)
//   {
//     if (string == nullptr)
//       {
//         return kbl::as_error ("String is nullptr!");
//       }
//     if (strlen (string) == 0)
//       {
//         return kbl::as_error ("String is empty!");
//       }
//     return kbl::ok (ktl::string_view (string));
//   }
//
// The input string must outlive uses of the successful returned view.
template <typename T>
[[nodiscard]] constexpr success<ktl::decay_t<T>>
ok (T &&value) noexcept (ktl::is_nothrow_constructible_v<ktl::decay_t<T>, T>)
{
  return success<ktl::decay_t<T>> (ktl::forward<T> (value));
}

// Error carrying E.  Returning error<E> disambiguates failure from success,
// and result<T, F> accepts it when F is constructible from E.  For example:
//
//   kbl::result<size_t, ktl::string_view> string_length (const char *string)
//   {
//     if (string == nullptr)
//       {
//         return kbl::error ("Argument to string_length is nullptr!");
//       }
//     return kbl::success (strlen (string));
//   }
template <typename E> class error
{
public:
  using error_type = E;

  // Construct the error payload in place from the supplied arguments.
  template <typename... Args>
    requires ktl::is_constructible_v<E, Args...>
  explicit constexpr error (Args &&...args) noexcept (
      ktl::is_nothrow_constructible_v<E, Args...>)
      : m_value (ktl::forward<Args> (args)...)
  {
  }

  // Copy/move support follows the underlying error type.
  constexpr error (const error &) = default;
  constexpr error (error &&) = default;
  constexpr error &operator= (const error &) = default;
  constexpr error &operator= (error &&) = default;

private:
  template <typename, typename> friend class result;

  E m_value;
};

// Single-value error expressions use C++23 class template argument deduction.
template <typename E> error (E) -> error<E>;

// Deduced error-tag convenience function.  C++23 callers can also spell this
// error (value); as_error is vocabulary rather than a language workaround.
//
//   kbl::result<ktl::string_view, ktl::string_view>
//   make_nonempty_view (const char *string)
//   {
//     if (string == nullptr)
//       {
//         return kbl::as_error ("String is nullptr!");
//       }
//     if (strlen (string) == 0)
//       {
//         return kbl::as_error ("String is empty!");
//       }
//     return kbl::ok (ktl::string_view (string));
//   }
template <typename E>
[[nodiscard]] constexpr error<ktl::decay_t<E>>
as_error (E &&value) noexcept (
    ktl::is_nothrow_constructible_v<ktl::decay_t<E>, E>)
{
  return error<ktl::decay_t<E>> (ktl::forward<E> (value));
}

// Value-or-error result, with failed as the default error type.  Neither
// payload is a reference type; use an explicit pointer/reference wrapper when
// borrowed storage is required.
template <typename T, typename E = failed> class result;

namespace detail
{

enum class result_state : unsigned char
{
  EMPTY = 0,
  VALUE,
  ERROR,
};

template <typename T> inline constexpr bool is_success_v = false;

template <typename... Ts>
inline constexpr bool is_success_v<success<Ts...>> = true;

template <typename T> inline constexpr bool is_error_v = false;

template <typename E> inline constexpr bool is_error_v<error<E>> = true;

// Detects kbl::result<T, E> and any class derived from it (e.g. lx::result).
template <typename T> struct is_result_helper
{
  template <typename U, typename F>
  static constexpr ktl::true_type match (const result<U, F> &);
  static constexpr ktl::false_type match (...);

  static constexpr bool VALUE
      = decltype (match (ktl::declval<const T &> ()))::value;
};

template <> struct is_result_helper<void>
{
  static constexpr bool VALUE = false;
};

template <typename T>
inline constexpr bool is_result_v
    = is_result_helper<ktl::remove_cvref_t<T>>::VALUE;

template <typename T>
inline constexpr bool is_result_or_tag_v
    = is_result_v<T> || is_success_v<ktl::remove_cvref_t<T>>
      || is_error_v<ktl::remove_cvref_t<T>>
      || ktl::is_same_v<ktl::remove_cvref_t<T>, failed>;

template <typename T>
constexpr decltype (auto)
result_arrow (T &val) noexcept
{
  if constexpr (ktl::is_pointer_v<T> || requires { val.operator->(); })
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
  if constexpr (ktl::is_pointer_v<T> || requires { val.operator->(); })
    {
      return val;
    }
  else
    {
      return &val;
    }
}

} // namespace detail

// One-value specialization.  Conditional defaulted special members preserve
// the payloads' trivial copy/move/destruction properties where applicable.
template <typename T, typename E> class [[nodiscard]] result
{
  static_assert (!ktl::is_reference_v<T>, "kbl::result<T&, E> is unsupported");
  static_assert (!ktl::is_reference_v<E>, "kbl::result<T, E&> is unsupported");
  static_assert (!detail::is_success_v<ktl::decay_t<E>>,
                 "kbl::success may not be used as the error type");
  static_assert (!ktl::is_same_v<failed, ktl::decay_t<T>>,
                 "kbl::failed may not be used as the value type");

public:
  using value_type = T;
  using error_type = E;

  // Construct a successful T in place, including types that cannot be moved.
  template <typename... Args>
    requires ktl::is_constructible_v<T, Args...>
  explicit constexpr result (
      ktl::in_place_t, success<>,
      Args &&...args) noexcept (ktl::is_nothrow_constructible_v<T, Args...>)
      : m_value (ktl::forward<Args> (args)...),
        m_state (detail::result_state::VALUE)
  {
  }

  // Implicit conversion from a compatible success payload.
  template <typename U>
    requires ktl::is_constructible_v<T, U &&>
  constexpr result (success<U> value) noexcept (
      ktl::is_nothrow_constructible_v<T, U &&>)
      : m_value (ktl::move (value.m_value)),
        m_state (detail::result_state::VALUE)
  {
  }

  // Implicit conversion from a compatible error payload.
  template <typename F>
    requires ktl::is_constructible_v<E, F &&>
  constexpr result (error<F> failure) noexcept (
      ktl::is_nothrow_constructible_v<E, F &&>)
      : m_error (ktl::move (failure.m_value)),
        m_state (detail::result_state::ERROR)
  {
  }

  // Payload-free failure is accepted only when the error type is failed.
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

  // Exactly one predicate is true for a normal success/error result.  Both
  // are false only in the protected EMPTY state used by derived types.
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

  // Borrow/move the success payload, requiring is_ok ().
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

  // Borrow/move the error payload, requiring is_error ().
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

  // Move the payload into a success tag for propagation.  Requires success;
  // the source remains successful with the moved-from value still alive.
  [[nodiscard]] constexpr success<T>
  take_value () noexcept (ktl::is_nothrow_move_constructible_v<T>)
  {
    LX_ASSERT_MSG (is_ok (),
                   "kbl::result: take_value() called without a value");
    return success<T> (ktl::move (m_value));
  }

  // Move the error into a tag, preserving the source's error state.
  // Requires is_error (); the tag can initialize results with other values.
  [[nodiscard]] constexpr error<E>
  take_error () noexcept (ktl::is_nothrow_move_constructible_v<E>)
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result: take_error() called without an error");
    return error<E> (ktl::move (m_error));
  }

  // Return the value on success, or construct T from the fallback on error.
  // The const-lvalue form copies the held value; the rvalue form moves it.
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

  // Access success members.  Pointer-like T delegates through operator->;
  // ordinary T is addressed directly.  As with value (), success is required.
  [[nodiscard]] constexpr decltype (auto)
  operator->() noexcept
  {
    return detail::result_arrow (value ());
  }

  [[nodiscard]] constexpr decltype (auto)
  operator->() const noexcept
  {
    return detail::result_arrow (value ());
  }

  // Dereference is syntax sugar for value (), with the same state requirement.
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

  // Transform E through fn into result<T, E2>, passing success through.
  // If E2 is directly constructible from E, a converting result constructor
  // can be used instead.  Rvalue overloads move non-const payloads;
  // const overloads retain the payload's const qualification.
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

  // Augment an existing error through E::operator+=.  E must be a class type
  // supporting the supplied payload, and this result must contain an error.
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

  // Reset is reserved for derived types with an explicit empty-state use case.
  // It destroys the active payload; ordinary result propagation should use
  // success/error tags instead of exposing an empty public outcome.
  constexpr void
  reset () noexcept
  {
    destroy ();
    m_dummy = 0;
    m_state = detail::result_state::EMPTY;
  }

private:
  template <typename, typename> friend class result;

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

  // Move the active payload member, rather than the enclosing result object.
  template <typename U, typename F>
  constexpr void
  convert_construct (
      // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
      result<U, F> &&other)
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

// Valueless-success specialization.  Its error and mapping operations follow
// the one-value result; there is no success payload accessor or dereference.
template <typename E> class [[nodiscard]] result<void, E>
{
  static_assert (!ktl::is_reference_v<E>,
                 "kbl::result<void, E&> is unsupported");
  static_assert (!detail::is_success_v<ktl::decay_t<E>>,
                 "kbl::success may not be used as the error type");

public:
  using value_type = void;
  using error_type = E;

  // Convert the valueless success tag returned by ok ().
  constexpr result (success<>) noexcept
      : m_dummy (0), m_state (detail::result_state::VALUE)
  {
  }

  // Convert an error whose payload can construct E.
  template <typename F>
    requires ktl::is_constructible_v<E, F &&>
  constexpr result (error<F> failure) noexcept (
      ktl::is_nothrow_constructible_v<E, F &&>)
      : m_error (ktl::move (failure.m_value)),
        m_state (detail::result_state::ERROR)
  {
  }

  // Accept payload-free failure only for the default failed error type.
  constexpr result (failed) noexcept
    requires ktl::is_same_v<E, failed>
      : m_error (), m_state (detail::result_state::ERROR)
  {
  }

  // Preserve the outcome while converting a compatible error type.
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

  // Success/error predicates; derived classes alone can expose an EMPTY state.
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

  // Error access requires is_error (), preserving const/value qualification.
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

  // Move an existing error into a tag for propagation, leaving its state
  // unchanged and its source payload potentially moved from.
  [[nodiscard]] constexpr error<E>
  take_error () noexcept (ktl::is_nothrow_move_constructible_v<E>)
  {
    LX_ASSERT_MSG (is_error (),
                   "kbl::result<void>: take_error() called without an error");
    return error<E> (ktl::move (m_error));
  }

  // Transform only the error into result<void, E2>; successful results remain
  // valueless successes.  Rvalue overloads move non-const errors through fn.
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
  map_error (Fn &&fn) const
      & -> result<void, ktl::decay_t<ktl::invoke_result_t<Fn, const E &>>>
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
  map_error (Fn &&fn) const
      && -> result<void, ktl::decay_t<ktl::invoke_result_t<Fn, const E &&>>>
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
  // Derived types may use the same protected EMPTY/reset facilities as the
  // one-value result.  Ordinary callers construct success or error instead.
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
  template <typename, typename> friend class result;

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
//
// Compare results of the same value arity with comparable values, or compare
// a one-value result to a compatible plain value.  success<> tests success;
// failed tests failure.  result/error wrapper operands are excluded from the
// plain-value overloads, including derived result types.
//
// Ordering follows optional's empty/nonempty ordering: an error is below a
// success and two errors compare equal regardless of their error payloads.
// Only is_ok and success values participate; actual error values are never
// compared.  Valueless-success results support state equality comparisons.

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
