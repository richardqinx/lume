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

// Move-only RAII wrapper for a callable taking no arguments.  The pending
// action runs on scope exit unless canceled, called early, or moved to another
// scope.  This wrapper is not thread-safe.
//
// Unlike the upstream deferred_action, scope_exit has no empty default
// construction, target reassignment, or move assignment.  Construct it with
// the desired action, transfer it with the move constructor, and use call or
// cancel to discharge that action explicitly.  See defer below for examples.
template <typename Fn> class [[nodiscard]] scope_exit
{
public:
  // Construct a pending action by moving or copying its callable target.
  constexpr explicit scope_exit (Fn &&fn) noexcept (
      ktl::is_nothrow_move_constructible_v<Fn>)
      : m_fn (ktl::move (fn))
  {
  }

  constexpr explicit scope_exit (const Fn &fn) : m_fn (fn) {}

  // Transfer the pending action, leaving other without an action to invoke.
  constexpr scope_exit (scope_exit &&other) noexcept (
      ktl::is_nothrow_move_constructible_v<Fn>)
      : m_fn (ktl::move (other.m_fn))
  {
    other.m_fn.reset ();
  }

  scope_exit (const scope_exit &) = delete;
  scope_exit &operator= (const scope_exit &) = delete;
  scope_exit &operator= (scope_exit &&) = delete;

  // True if an action remains pending.
  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_fn.has_value ();
  }

  // Invoke and release a pending action, if one remains.
  constexpr ~scope_exit () { call (); }

  // Release the pending action without invoking it.
  constexpr void
  cancel () noexcept
  {
    m_fn.reset ();
  }

  // Invoke the action now and disarm the wrapper.  Moving the callable to a
  // local and clearing m_fn before invocation protects against re-entrancy.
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

// Defer a no-argument callable until the returned wrapper leaves scope.
//
//   void greeting ()
//   {
//     auto goodbye = kbl::defer ([] { puts ("Goodbye!"); });
//     puts ("Hello...");
//   }
//
// This prints Hello... followed by Goodbye!.  Cancellation prevents execution:
//
//   void do_nothing ()
//   {
//     auto action = kbl::defer ([] { puts ("I'm not here."); });
//     action.cancel ();
//   }
//
// To execute one action and then arm a replacement, use separate guards rather
// than the target/move assignment supplied by upstream deferred_action:
//
//   void replace_action ()
//   {
//     auto first = kbl::defer ([] { puts ("This runs first."); });
//     first.call ();
//     auto next = kbl::defer ([] { puts ("This runs afterwards."); });
//   }
template <typename Fn>
[[nodiscard]] constexpr scope_exit<ktl::decay_t<Fn>>
defer (Fn &&fn)
{
  return scope_exit<ktl::decay_t<Fn>> (ktl::forward<Fn> (fn));
}

} // namespace kbl

#endif // KBL_SCOPE_EXIT_H
