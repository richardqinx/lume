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
// RAII scope-exit cleanup helper (replaces goto-based error unwinding).

#ifndef KBL_SCOPE_EXIT_H
#define KBL_SCOPE_EXIT_H

#include <ktl/optional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

namespace kbl
{

template <typename Fn>
class [[nodiscard]] scope_exit
{
public:
  constexpr explicit scope_exit (Fn &&fn) noexcept (
      ktl::is_nothrow_move_constructible_v<Fn>)
      : m_fn (ktl::move (fn))
  {
  }

  constexpr explicit scope_exit (const Fn &fn) : m_fn (fn) {}

  constexpr scope_exit (scope_exit &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<Fn>)
      : m_fn (ktl::move (other.m_fn))
  {
    other.m_fn.reset ();
  }

  scope_exit (const scope_exit &) = delete;
  scope_exit &operator= (const scope_exit &) = delete;
  scope_exit &operator= (scope_exit &&) = delete;

  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_fn.has_value ();
  }

  constexpr ~scope_exit ()
  {
    call ();
  }

  constexpr void
  cancel () noexcept
  {
    m_fn.reset ();
  }

  constexpr void
  call ()
  {
    if (m_fn.has_value ())
      {
        Fn fn = ktl::move (*m_fn);
        m_fn.reset ();
        fn ();
      }
  }

private:
  ktl::optional<Fn> m_fn;
};

template <typename Fn>
[[nodiscard]] constexpr scope_exit<ktl::decay_t<Fn>>
defer (Fn &&fn)
{
  return scope_exit<ktl::decay_t<Fn>> (ktl::forward<Fn> (fn));
}

} // namespace kbl

#endif // KBL_SCOPE_EXIT_H
