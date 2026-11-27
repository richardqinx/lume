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
// Exception-free, allocation-free result<T, E> error-handling type.

#ifndef KBL_RESULT_H
#define KBL_RESULT_H

#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <lume/new.h>

namespace kbl
{

template <typename E>
struct error_value
{
  E value;

  constexpr explicit error_value (const E &e) : value (e) {}
  constexpr explicit error_value (E &&e) noexcept (
      ktl::is_nothrow_move_constructible_v<E>)
      : value (ktl::move (e))
  {
  }
};

template <typename E>
[[nodiscard]] constexpr error_value<ktl::decay_t<E>>
err (E &&e)
{
  return error_value<ktl::decay_t<E>> (ktl::forward<E> (e));
}

struct ok_void_t
{
  explicit constexpr ok_void_t () noexcept = default;
};

[[nodiscard]] constexpr ok_void_t
ok () noexcept
{
  return ok_void_t{};
}

template <typename T>
[[nodiscard]] constexpr ktl::decay_t<T>
ok (T &&value) noexcept (ktl::is_nothrow_constructible_v<ktl::decay_t<T>, T>)
{
  return ktl::forward<T> (value);
}

template <typename T, typename E = int>
class [[nodiscard]] result
{
  static_assert (!ktl::is_reference_v<T>, "kbl::result<T&, E> is unsupported");
  static_assert (!ktl::is_reference_v<E>, "kbl::result<T, E&> is unsupported");

public:
  using value_type = T;
  using error_type = E;

  template <typename U = T>
  requires (!ktl::is_same_v<ktl::remove_cvref_t<U>, result>
            && !ktl::is_same_v<ktl::remove_cvref_t<U>, error_value<E>>
            && ktl::is_constructible_v<T, U>)
  constexpr result (U &&val) noexcept (ktl::is_nothrow_constructible_v<T, U>)
      : m_value (ktl::forward<U> (val)), m_ok (true)
  {
  }

  constexpr result (error_value<E> e) noexcept (
      ktl::is_nothrow_move_constructible_v<E>)
      : m_error (ktl::move (e.value)), m_ok (false)
  {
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
      : m_ok (other.m_ok)
  {
    if (m_ok)
      {
        ::new (static_cast<void *> (&m_value)) T (other.m_value);
      }
    else
      {
        ::new (static_cast<void *> (&m_error)) E (other.m_error);
      }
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
      : m_ok (other.m_ok)
  {
    if (m_ok)
      {
        ::new (static_cast<void *> (&m_value)) T (ktl::move (other.m_value));
      }
    else
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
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

  constexpr result &
  operator= (const result &other)
    requires (ktl::is_copy_constructible_v<T>
              && ktl::is_copy_constructible_v<E>
              && ktl::is_copy_assignable_v<T>
              && ktl::is_copy_assignable_v<E>)
  {
    if (this == &other)
      {
        return *this;
      }
    if (m_ok && other.m_ok)
      {
        m_value = other.m_value;
      }
    else if (!m_ok && !other.m_ok)
      {
        m_error = other.m_error;
      }
    else
      {
        destroy ();
        m_ok = other.m_ok;
        if (m_ok)
          {
            ::new (static_cast<void *> (&m_value)) T (other.m_value);
          }
        else
          {
            ::new (static_cast<void *> (&m_error)) E (other.m_error);
          }
      }
    return *this;
  }

  constexpr result &
  operator= (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<T>
      && ktl::is_nothrow_move_constructible_v<E>
      && ktl::is_nothrow_move_assignable_v<T>
      && ktl::is_nothrow_move_assignable_v<E>)
    requires (ktl::is_move_constructible_v<T>
              && ktl::is_move_constructible_v<E>
              && ktl::is_move_assignable_v<T>
              && ktl::is_move_assignable_v<E>)
  {
    if (this == &other)
      {
        return *this;
      }
    if (m_ok && other.m_ok)
      {
        m_value = ktl::move (other.m_value);
      }
    else if (!m_ok && !other.m_ok)
      {
        m_error = ktl::move (other.m_error);
      }
    else
      {
        destroy ();
        m_ok = other.m_ok;
        if (m_ok)
          {
            ::new (static_cast<void *> (&m_value)) T (
                ktl::move (other.m_value));
          }
        else
          {
            ::new (static_cast<void *> (&m_error)) E (
                ktl::move (other.m_error));
          }
      }
    return *this;
  }

  [[nodiscard]] constexpr bool
  is_ok () const noexcept
  {
    return m_ok;
  }

  [[nodiscard]] constexpr bool
  is_error () const noexcept
  {
    return !m_ok;
  }

  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_ok;
  }

  [[nodiscard]] constexpr T &
  value () & noexcept
  {
    LX_ASSERT_MSG (m_ok, "kbl::result: value() called on error");
    return m_value;
  }

  [[nodiscard]] constexpr const T &
  value () const & noexcept
  {
    LX_ASSERT_MSG (m_ok, "kbl::result: value() called on error");
    return m_value;
  }

  [[nodiscard]] constexpr T &&
  value () && noexcept
  {
    LX_ASSERT_MSG (m_ok, "kbl::result: value() called on error");
    return ktl::move (m_value);
  }

  [[nodiscard]] constexpr T
  take_value () && noexcept (ktl::is_nothrow_move_constructible_v<T>)
  {
    LX_ASSERT_MSG (m_ok, "kbl::result: take_value() called on error");
    return ktl::move (m_value);
  }

  [[nodiscard]] constexpr E &
  error () & noexcept
  {
    LX_ASSERT_MSG (!m_ok, "kbl::result: error() called on ok");
    return m_error;
  }

  [[nodiscard]] constexpr const E &
  error () const & noexcept
  {
    LX_ASSERT_MSG (!m_ok, "kbl::result: error() called on ok");
    return m_error;
  }

  [[nodiscard]] constexpr E
  take_error () && noexcept (ktl::is_nothrow_move_constructible_v<E>)
  {
    LX_ASSERT_MSG (!m_ok, "kbl::result: take_error() called on ok");
    return ktl::move (m_error);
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

  [[nodiscard]] constexpr T *
  operator-> () noexcept
  {
    return &value ();
  }

  [[nodiscard]] constexpr const T *
  operator-> () const noexcept
  {
    return &value ();
  }

  template <typename U>
  [[nodiscard]] constexpr T
  value_or (U &&default_value) const &
  {
    if (m_ok)
      {
        return m_value;
      }
    return static_cast<T> (ktl::forward<U> (default_value));
  }

  template <typename U>
  [[nodiscard]] constexpr T
  value_or (U &&default_value) &&
  {
    if (m_ok)
      {
        return ktl::move (m_value);
      }
    return static_cast<T> (ktl::forward<U> (default_value));
  }

private:
  constexpr void
  destroy () noexcept
  {
    if (m_ok)
      {
        if constexpr (!ktl::is_trivially_destructible_v<T>)
          {
            m_value.~T ();
          }
      }
    else
      {
        if constexpr (!ktl::is_trivially_destructible_v<E>)
          {
            m_error.~E ();
          }
      }
  }

  union
  {
    T m_value;
    E m_error;
  };
  bool m_ok;
};

template <typename E>
class [[nodiscard]] result<void, E>
{
  static_assert (!ktl::is_reference_v<E>,
                 "kbl::result<void, E&> is unsupported");

public:
  using value_type = void;
  using error_type = E;

  constexpr result () noexcept : m_dummy (), m_ok (true) {}
  constexpr result (ok_void_t) noexcept : m_dummy (), m_ok (true) {}

  constexpr result (error_value<E> e) noexcept (
      ktl::is_nothrow_move_constructible_v<E>)
      : m_error (ktl::move (e.value)), m_ok (false)
  {
  }

  constexpr result (const result &)
    requires (ktl::is_trivially_copy_constructible_v<E>)
  = default;

  constexpr result (const result &other)
    requires (ktl::is_copy_constructible_v<E>
              && !ktl::is_trivially_copy_constructible_v<E>)
      : m_dummy (), m_ok (other.m_ok)
  {
    if (!m_ok)
      {
        ::new (static_cast<void *> (&m_error)) E (other.m_error);
      }
  }

  constexpr result (result &&) noexcept
    requires (ktl::is_trivially_move_constructible_v<E>)
  = default;

  constexpr result (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<E>)
    requires (ktl::is_move_constructible_v<E>
              && !ktl::is_trivially_move_constructible_v<E>)
      : m_dummy (), m_ok (other.m_ok)
  {
    if (!m_ok)
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
      }
  }

  constexpr ~result ()
    requires (ktl::is_trivially_destructible_v<E>)
  = default;

  constexpr ~result ()
    requires (!ktl::is_trivially_destructible_v<E>)
  {
    if (!m_ok)
      {
        m_error.~E ();
      }
  }

  constexpr result &
  operator= (const result &other)
    requires (ktl::is_copy_constructible_v<E> && ktl::is_copy_assignable_v<E>)
  {
    if (this == &other)
      {
        return *this;
      }
    if (!m_ok && !other.m_ok)
      {
        m_error = other.m_error;
      }
    else if (!m_ok && other.m_ok)
      {
        if constexpr (!ktl::is_trivially_destructible_v<E>)
          {
            m_error.~E ();
          }
        m_ok = true;
      }
    else if (m_ok && !other.m_ok)
      {
        ::new (static_cast<void *> (&m_error)) E (other.m_error);
        m_ok = false;
      }
    return *this;
  }

  constexpr result &
  operator= (result &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<E>
      && ktl::is_nothrow_move_assignable_v<E>)
    requires (ktl::is_move_constructible_v<E> && ktl::is_move_assignable_v<E>)
  {
    if (this == &other)
      {
        return *this;
      }
    if (!m_ok && !other.m_ok)
      {
        m_error = ktl::move (other.m_error);
      }
    else if (!m_ok && other.m_ok)
      {
        if constexpr (!ktl::is_trivially_destructible_v<E>)
          {
            m_error.~E ();
          }
        m_ok = true;
      }
    else if (m_ok && !other.m_ok)
      {
        ::new (static_cast<void *> (&m_error)) E (ktl::move (other.m_error));
        m_ok = false;
      }
    return *this;
  }

  [[nodiscard]] constexpr bool
  is_ok () const noexcept
  {
    return m_ok;
  }

  [[nodiscard]] constexpr bool
  is_error () const noexcept
  {
    return !m_ok;
  }

  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_ok;
  }

  [[nodiscard]] constexpr E &
  error () & noexcept
  {
    LX_ASSERT_MSG (!m_ok, "kbl::result<void>: error() called on ok");
    return m_error;
  }

  [[nodiscard]] constexpr const E &
  error () const & noexcept
  {
    LX_ASSERT_MSG (!m_ok, "kbl::result<void>: error() called on ok");
    return m_error;
  }

  [[nodiscard]] constexpr E
  take_error () && noexcept (ktl::is_nothrow_move_constructible_v<E>)
  {
    LX_ASSERT_MSG (!m_ok, "kbl::result<void>: take_error() called on ok");
    return ktl::move (m_error);
  }

private:
  union
  {
    char m_dummy;
    E m_error;
  };
  bool m_ok;
};

} // namespace kbl

#endif // KBL_RESULT_H
