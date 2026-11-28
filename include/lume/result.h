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
// Status-specialized result type for the Lume kernel.
//
// Lume error-handling rules:
// - Success/failure status only:       lx_status_t
// - Value or kernel status code:       lx::result<T>
// - Value or module-specific error:    kbl::result<T, Error>
// - Optional absence (not an error):   ktl::optional<T>
// - Broken internal invariant:         LX_ASSERT / LX_DEBUG_ASSERT / LX_PANIC

#ifndef LUME_RESULT_H
#define LUME_RESULT_H

#include <kbl/result.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <lume/status.h>

namespace lx
{

using kbl::as_error;
using kbl::error;
using kbl::failed;
using kbl::ok;
using kbl::success;
using error_result = error<lx_status_t>;

template <typename T = void>
class [[nodiscard]] result : public kbl::result<T, lx_status_t>
{
  using base = kbl::result<T, lx_status_t>;

public:
  using base::base;

  constexpr result (const result &) = default;
  constexpr result (result &&) = default;
  constexpr result &operator= (const result &) = default;
  constexpr result &operator= (result &&) = default;
  constexpr ~result () = default;

  // Reject LX_OK as an error status on all error-construction paths.
  constexpr result (kbl::error<lx_status_t> failure) noexcept : base (failure)
  {
    LX_ASSERT_MSG (base::error_value () != LX_OK,
                   "lx::result: LX_OK cannot be an error");
  }

  template <typename F>
    requires (!ktl::is_same_v<F, lx_status_t>
              && ktl::is_constructible_v<lx_status_t, F &&>)
  constexpr result (kbl::error<F> failure) noexcept (
      ktl::is_nothrow_constructible_v<lx_status_t, F &&>)
      : base (ktl::move (failure))
  {
    LX_ASSERT_MSG (base::error_value () != LX_OK,
                   "lx::result: LX_OK cannot be an error");
  }

  template <typename U, typename F>
    requires (!ktl::is_same_v<base, kbl::result<U, F>>
              && ktl::is_constructible_v<T, U &&>
              && ktl::is_constructible_v<lx_status_t, F &&>)
  constexpr result (kbl::result<U, F> other) noexcept (
      ktl::is_nothrow_constructible_v<T, U &&>
      && ktl::is_nothrow_constructible_v<lx_status_t, F &&>)
      : base (ktl::move (other))
  {
    validate ();
  }

  constexpr explicit result (const base &other) : base (other) { validate (); }

  constexpr explicit result (base &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<base>)
      : base (ktl::move (other))
  {
    validate ();
  }

  [[nodiscard]] constexpr lx_status_t
  status_value () const noexcept
  {
    return this->is_error () ? base::error_value () : LX_OK;
  }

  [[nodiscard]] constexpr const char *
  status_string () const noexcept
  {
    return lx_status_string (status_value ());
  }

protected:
  constexpr result () noexcept = default;

private:
  constexpr void
  validate () const noexcept
  {
    if (base::is_error ())
      {
        LX_ASSERT_MSG (base::error_value () != LX_OK,
                       "lx::result: LX_OK cannot be an error");
      }
  }
};

template <>
class [[nodiscard]] result<void> : public kbl::result<void, lx_status_t>
{
  using base = kbl::result<void, lx_status_t>;

public:
  using base::base;

  constexpr result (const result &) noexcept = default;
  constexpr result (result &&) noexcept = default;
  constexpr result &operator= (const result &) noexcept = default;
  constexpr result &operator= (result &&) noexcept = default;
  constexpr ~result () = default;

  constexpr result (kbl::error<lx_status_t> failure) noexcept : base (failure)
  {
    LX_ASSERT_MSG (base::error_value () != LX_OK,
                   "lx::result<void>: LX_OK cannot be an error");
  }

  template <typename F>
    requires (!ktl::is_same_v<F, lx_status_t>
              && ktl::is_constructible_v<lx_status_t, F &&>)
  constexpr result (kbl::error<F> failure) noexcept (
      ktl::is_nothrow_constructible_v<lx_status_t, F &&>)
      : base (ktl::move (failure))
  {
    LX_ASSERT_MSG (base::error_value () != LX_OK,
                   "lx::result<void>: LX_OK cannot be an error");
  }

  template <typename F>
    requires (!ktl::is_same_v<lx_status_t, F>
              && ktl::is_constructible_v<lx_status_t, F &&>)
  constexpr result (kbl::result<void, F> other) noexcept (
      ktl::is_nothrow_constructible_v<lx_status_t, F &&>)
      : base (ktl::move (other))
  {
    validate ();
  }

  constexpr explicit result (const base &other) noexcept : base (other)
  {
    validate ();
  }

  constexpr explicit result (base &&other) noexcept : base (ktl::move (other))
  {
    validate ();
  }

  [[nodiscard]] constexpr lx_status_t
  status_value () const noexcept
  {
    return this->is_error () ? base::error_value () : LX_OK;
  }

  [[nodiscard]] constexpr const char *
  status_string () const noexcept
  {
    return lx_status_string (status_value ());
  }

protected:
  constexpr result () noexcept = default;

private:
  constexpr void
  validate () const noexcept
  {
    if (base::is_error ())
      {
        LX_ASSERT_MSG (base::error_value () != LX_OK,
                       "lx::result<void>: LX_OK cannot be an error");
      }
  }
};

// Bridge helpers for code returning raw lx_status_t.
[[nodiscard]] constexpr result<>
make_result (lx_status_t status) noexcept
{
  if (status == LX_OK)
    {
      return ok ();
    }
  return error_result (status);
}

template <typename T>
[[nodiscard]] constexpr result<ktl::remove_reference_t<T>>
make_result (lx_status_t status, T &&value) noexcept (
    ktl::is_nothrow_constructible_v<ktl::remove_reference_t<T>, T>)
{
  if (status == LX_OK)
    {
      return ok (ktl::forward<T> (value));
    }
  return error_result (status);
}

} // namespace lx

#endif // LUME_RESULT_H
