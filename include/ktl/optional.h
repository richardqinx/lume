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
// Freestanding C++23 <optional> subset for the Lume kernel.

#ifndef KTL_OPTIONAL_H
#define KTL_OPTIONAL_H

#include <ktl/detail/verbose_abort.h>
#include <ktl/functional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/new.h>

namespace ktl
{

struct nullopt_t
{
  explicit constexpr nullopt_t (int) noexcept {}
};

inline constexpr nullopt_t nullopt{0};

template <typename T>
class optional
{
  static_assert (!is_reference_v<T>, "ktl::optional<T&> is not supported");
  static_assert (!is_same_v<remove_cv_t<T>, nullopt_t>,
                 "ktl::optional<nullopt_t> is ill-formed");
  static_assert (!is_same_v<remove_cv_t<T>, in_place_t>,
                 "ktl::optional<in_place_t> is ill-formed");

public:
  using value_type = T;

  constexpr optional () noexcept : m_dummy (), m_has_value (false) {}
  constexpr optional (nullopt_t) noexcept : m_dummy (), m_has_value (false) {}

  template <typename... Args>
  requires (is_constructible_v<T, Args...>)
  constexpr explicit optional (in_place_t, Args &&...args) noexcept (
      is_nothrow_constructible_v<T, Args...>)
      : m_value (forward<Args> (args)...), m_has_value (true)
  {
  }

  template <typename U = T>
  requires (!is_same_v<remove_cvref_t<U>, optional>
            && !is_same_v<remove_cvref_t<U>, in_place_t>
            && is_constructible_v<T, U>)
  constexpr optional (U &&value) noexcept (is_nothrow_constructible_v<T, U>)
      : m_value (forward<U> (value)), m_has_value (true)
  {
  }

  constexpr optional (const optional &)
    requires (is_trivially_copy_constructible_v<T>)
  = default;

  constexpr optional (const optional &other)
    requires (is_copy_constructible_v<T>
              && !is_trivially_copy_constructible_v<T>)
      : m_dummy (), m_has_value (false)
  {
    if (other.m_has_value)
      {
        construct (other.m_value);
      }
  }

  constexpr optional (optional &&) noexcept
    requires (is_trivially_move_constructible_v<T>)
  = default;

  constexpr optional (optional &&other) noexcept (
      is_nothrow_move_constructible_v<T>)
    requires (is_move_constructible_v<T>
              && !is_trivially_move_constructible_v<T>)
      : m_dummy (), m_has_value (false)
  {
    if (other.m_has_value)
      {
        construct (move (other.m_value));
      }
  }

  constexpr ~optional ()
    requires (is_trivially_destructible_v<T>)
  = default;

  constexpr ~optional ()
    requires (!is_trivially_destructible_v<T>)
  {
    reset ();
  }

  constexpr optional &
  operator= (nullopt_t) noexcept
  {
    reset ();
    return *this;
  }

  constexpr optional &operator= (const optional &)
    requires (is_trivially_copy_constructible_v<T>
              && is_trivially_copy_assignable_v<T>
              && is_trivially_destructible_v<T>)
  = default;

  constexpr optional &
  operator= (const optional &other)
    requires (is_copy_constructible_v<T> && is_copy_assignable_v<T>
              && !(is_trivially_copy_constructible_v<T>
                   && is_trivially_copy_assignable_v<T>
                   && is_trivially_destructible_v<T>))
  {
    if (this == &other)
      {
        return *this;
      }
    if (other.m_has_value)
      {
        if (m_has_value)
          {
            m_value = other.m_value;
          }
        else
          {
            construct (other.m_value);
          }
      }
    else
      {
        reset ();
      }
    return *this;
  }

  constexpr optional &operator= (optional &&) noexcept
    requires (is_trivially_move_constructible_v<T>
              && is_trivially_move_assignable_v<T>
              && is_trivially_destructible_v<T>)
  = default;

  constexpr optional &
  operator= (optional &&other) noexcept (
      is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T>)
    requires (is_move_constructible_v<T> && is_move_assignable_v<T>
              && !(is_trivially_move_constructible_v<T>
                   && is_trivially_move_assignable_v<T>
                   && is_trivially_destructible_v<T>))
  {
    if (this == &other)
      {
        return *this;
      }
    if (other.m_has_value)
      {
        if (m_has_value)
          {
            m_value = move (other.m_value);
          }
        else
          {
            construct (move (other.m_value));
          }
      }
    else
      {
        reset ();
      }
    return *this;
  }

  template <typename U = T>
  requires (!is_same_v<remove_cvref_t<U>, optional>
            && is_constructible_v<T, U> && is_assignable_v<T &, U>)
  constexpr optional &
  operator= (U &&value)
  {
    if (m_has_value)
      {
        m_value = forward<U> (value);
      }
    else
      {
        construct (forward<U> (value));
      }
    return *this;
  }

  [[nodiscard]] constexpr bool
  has_value () const noexcept
  {
    return m_has_value;
  }

  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_has_value;
  }

  [[nodiscard]] constexpr T &
  value () & noexcept
  {
    if (!m_has_value)
      {
        detail::__ktl_verbose_abort ("ktl::optional::value: disengaged");
      }
    return m_value;
  }

  [[nodiscard]] constexpr const T &
  value () const & noexcept
  {
    if (!m_has_value)
      {
        detail::__ktl_verbose_abort ("ktl::optional::value: disengaged");
      }
    return m_value;
  }

  [[nodiscard]] constexpr T &&
  value () && noexcept
  {
    if (!m_has_value)
      {
        detail::__ktl_verbose_abort ("ktl::optional::value: disengaged");
      }
    return move (m_value);
  }

  [[nodiscard]] constexpr const T &&
  value () const && noexcept
  {
    if (!m_has_value)
      {
        detail::__ktl_verbose_abort ("ktl::optional::value: disengaged");
      }
    return move (m_value);
  }

  [[nodiscard]] constexpr T &
  operator* () & noexcept
  {
    return m_value;
  }

  [[nodiscard]] constexpr const T &
  operator* () const & noexcept
  {
    return m_value;
  }

  [[nodiscard]] constexpr T &&
  operator* () && noexcept
  {
    return move (m_value);
  }

  [[nodiscard]] constexpr const T &&
  operator* () const && noexcept
  {
    return move (m_value);
  }

  [[nodiscard]] constexpr T *
  operator-> () noexcept
  {
    return &m_value;
  }

  [[nodiscard]] constexpr const T *
  operator-> () const noexcept
  {
    return &m_value;
  }

  template <typename U>
  [[nodiscard]] constexpr T
  value_or (U &&default_value) const &
  {
    if (m_has_value)
      {
        return m_value;
      }
    return static_cast<T> (forward<U> (default_value));
  }

  template <typename U>
  [[nodiscard]] constexpr T
  value_or (U &&default_value) &&
  {
    if (m_has_value)
      {
        return move (m_value);
      }
    return static_cast<T> (forward<U> (default_value));
  }

  template <typename... Args>
  T &
  emplace (Args &&...args)
  {
    reset ();
    construct (forward<Args> (args)...);
    return m_value;
  }

  constexpr void
  swap (optional &other) noexcept (
      is_nothrow_move_constructible_v<T> && noexcept (ktl::swap (declval<T &> (), declval<T &> ())))
  {
    if (m_has_value && other.m_has_value)
      {
        ktl::swap (m_value, other.m_value);
      }
    else if (m_has_value)
      {
        other.construct (ktl::move (m_value));
        reset ();
      }
    else if (other.m_has_value)
      {
        construct (ktl::move (other.m_value));
        other.reset ();
      }
  }

  template <typename F>
  [[nodiscard]] constexpr auto
  and_then (F &&f) &
  {
    using Result = remove_cvref_t<invoke_result_t<F, T &>>;
    if (m_has_value)
      {
        return ktl::invoke (forward<F> (f), m_value);
      }
    return Result{};
  }

  template <typename F>
  [[nodiscard]] constexpr auto
  and_then (F &&f) const &
  {
    using Result = remove_cvref_t<invoke_result_t<F, const T &>>;
    if (m_has_value)
      {
        return ktl::invoke (forward<F> (f), m_value);
      }
    return Result{};
  }

  template <typename F>
  [[nodiscard]] constexpr auto
  and_then (F &&f) &&
  {
    using Result = remove_cvref_t<invoke_result_t<F, T &&>>;
    if (m_has_value)
      {
        return ktl::invoke (forward<F> (f), ktl::move (m_value));
      }
    return Result{};
  }

  template <typename F>
  [[nodiscard]] constexpr auto
  and_then (F &&f) const &&
  {
    using Result = remove_cvref_t<invoke_result_t<F, const T &&>>;
    if (m_has_value)
      {
        return ktl::invoke (forward<F> (f), move (m_value));
      }
    return Result{};
  }

  template <typename F>
    requires (!is_void_v<remove_cvref_t<invoke_result_t<F, T &>>>
              && !is_reference_v<invoke_result_t<F, T &>>)
  [[nodiscard]] constexpr auto
  transform (F &&f) &
  {
    using U = remove_cvref_t<invoke_result_t<F, T &>>;
    if (m_has_value)
      {
        return optional<U> (in_place, ktl::invoke (forward<F> (f), m_value));
      }
    return optional<U>{};
  }

  template <typename F>
    requires (!is_void_v<remove_cvref_t<invoke_result_t<F, const T &>>>
              && !is_reference_v<invoke_result_t<F, const T &>>)
  [[nodiscard]] constexpr auto
  transform (F &&f) const &
  {
    using U = remove_cvref_t<invoke_result_t<F, const T &>>;
    if (m_has_value)
      {
        return optional<U> (in_place, ktl::invoke (forward<F> (f), m_value));
      }
    return optional<U>{};
  }

  template <typename F>
    requires (!is_void_v<remove_cvref_t<invoke_result_t<F, T &&>>>
              && !is_reference_v<invoke_result_t<F, T &&>>)
  [[nodiscard]] constexpr auto
  transform (F &&f) &&
  {
    using U = remove_cvref_t<invoke_result_t<F, T &&>>;
    if (m_has_value)
      {
        return optional<U> (
            in_place, ktl::invoke (forward<F> (f), ktl::move (m_value)));
      }
    return optional<U>{};
  }

  template <typename F>
    requires (!is_void_v<remove_cvref_t<invoke_result_t<F, const T &&>>>
              && !is_reference_v<invoke_result_t<F, const T &&>>)
  [[nodiscard]] constexpr auto
  transform (F &&f) const &&
  {
    using U = remove_cvref_t<invoke_result_t<F, const T &&>>;
    if (m_has_value)
      {
        return optional<U> (
            in_place, ktl::invoke (forward<F> (f), move (m_value)));
      }
    return optional<U>{};
  }

  template <typename F>
  [[nodiscard]] constexpr optional
  or_else (F &&f) const &
  {
    if (m_has_value)
      {
        return *this;
      }
    return ktl::invoke (forward<F> (f));
  }

  template <typename F>
  [[nodiscard]] constexpr optional
  or_else (F &&f) &&
  {
    if (m_has_value)
      {
        return ktl::move (*this);
      }
    return ktl::invoke (forward<F> (f));
  }

  template <typename F>
  [[nodiscard]] constexpr optional
  or_else (F &&f) const &&
  {
    if (m_has_value)
      {
        return move (*this);
      }
    return ktl::invoke (forward<F> (f));
  }

  constexpr void
  reset () noexcept
  {
    if (m_has_value)
      {
        if constexpr (!is_trivially_destructible_v<T>)
          {
            m_value.~T ();
          }
        m_has_value = false;
      }
  }

private:
  template <typename... Args>
  void
  construct (Args &&...args)
  {
    ::new (static_cast<void *> (&m_value)) T (forward<Args> (args)...);
    m_has_value = true;
  }

  union
  {
    char m_dummy;
    T m_value;
  };
  bool m_has_value;
};

template <typename T>
[[nodiscard]] constexpr bool
operator== (const optional<T> &lhs, const optional<T> &rhs)
{
  if (lhs.has_value () != rhs.has_value ())
    {
      return false;
    }
  if (!lhs.has_value ())
    {
      return true;
    }
  return *lhs == *rhs;
}

template <typename T>
[[nodiscard]] constexpr bool
operator== (const optional<T> &opt, nullopt_t) noexcept
{
  return !opt.has_value ();
}

template <typename T>
[[nodiscard]] constexpr bool
operator== (nullopt_t, const optional<T> &opt) noexcept
{
  return !opt.has_value ();
}

template <typename T, typename U>
[[nodiscard]] constexpr bool
operator== (const optional<T> &opt, const U &value)
{
  return opt.has_value () && *opt == value;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool
operator== (const U &value, const optional<T> &opt)
{
  return opt.has_value () && value == *opt;
}

template <typename T>
[[nodiscard]] constexpr optional<decay_t<T>>
make_optional (T &&value)
{
  return optional<decay_t<T>> (forward<T> (value));
}

template <typename T, typename... Args>
[[nodiscard]] constexpr optional<T>
make_optional (Args &&...args)
{
  return optional<T> (in_place, forward<Args> (args)...);
}

template <typename T>
[[nodiscard]] constexpr bool
operator!= (const optional<T> &lhs, const optional<T> &rhs)
{
  return !(lhs == rhs);
}

template <typename T>
[[nodiscard]] constexpr bool
operator< (const optional<T> &lhs, const optional<T> &rhs)
{
  if (!rhs.has_value ())
    {
      return false;
    }
  if (!lhs.has_value ())
    {
      return true;
    }
  return *lhs < *rhs;
}

template <typename T>
[[nodiscard]] constexpr bool
operator<= (const optional<T> &lhs, const optional<T> &rhs)
{
  return !(rhs < lhs);
}

template <typename T>
[[nodiscard]] constexpr bool
operator> (const optional<T> &lhs, const optional<T> &rhs)
{
  return rhs < lhs;
}

template <typename T>
[[nodiscard]] constexpr bool
operator>= (const optional<T> &lhs, const optional<T> &rhs)
{
  return !(lhs < rhs);
}

template <typename T>
[[nodiscard]] constexpr bool
operator!= (const optional<T> &opt, nullopt_t) noexcept
{
  return opt.has_value ();
}

template <typename T>
[[nodiscard]] constexpr bool
operator!= (nullopt_t, const optional<T> &opt) noexcept
{
  return opt.has_value ();
}

template <typename T, typename U>
[[nodiscard]] constexpr bool
operator!= (const optional<T> &opt, const U &value)
{
  return !(opt == value);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool
operator!= (const U &value, const optional<T> &opt)
{
  return !(value == opt);
}

} // namespace ktl

#endif // KTL_OPTIONAL_H
