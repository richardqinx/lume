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
 * Adapted from Fuchsia Zircon's lib/uart/sync.h (BSD-style license).
 */
// Synchronization policy interface and unsynchronized default for lib/uart.

#ifndef LIB_UART_SYNC_H
#define LIB_UART_SYNC_H

#include <lib/arch/intrin.h>
#include <lume/thread_annotations.h>

namespace uart
{

// Degenerate unsynchronized policy used in early single-CPU polling or panic
// contexts; also documents the SyncPolicy interface required by kernel_driver.
// Degenerate case of unsynchronized policy, that provides the expected API to
// be implemented when another policy needs to be used.
struct unsynchronized_policy
{
  // The |lock| consists of any environment specific capability providing
  // synchronization primitives.
  //  * |lock| must be default-constructible.
  //  * |lock| acquisition and release is private to the declared |guard|.
  //  * |lock| must model a version of TA Capabilities.
  //  * |MemberOf| is the containing type where |lock| is embedded as a member.
  template <typename MemberOf> struct TA_CAP ("uart") lock
  {
    constexpr lock () = default;
  };

  // The |guard| consists of any environment specific scoped capability that
  // presents itself as a RAII for acquiring the opaque |LockType|.
  //  * |guard| must be constructible from (|lock*|, const char* |tag|).
  //  * |LockPolicy| is forwarded to |guard| type.
  template <typename LockPolicy> class TA_SCOPED_CAP guard
  {
  public:
    template <typename LockType>
    guard (LockType *lck, const char *tag) noexcept TA_ACQ (lck)
    {
      (void)lck;
      (void)tag;
    }

    ~guard () noexcept TA_REL () = default;

    guard (const guard &) = delete;
    guard &operator= (const guard &) = delete;
    guard (guard &&) = delete;
    guard &operator= (guard &&) = delete;
  };

  // Environment-specific waiting mechanism. wait() is called with the guard
  // held and receives an enable_tx_interrupt callback for blocking policies.
  // A blocking implementation must also provide a wake mechanism so the
  // interrupt handler can resume waiting writers; that handler calls wake()
  // through tx_interrupt. The unsynchronized policy merely yields and polls,
  // and does not enable interrupts or require an interrupt-side wake().
  struct waiter
  {
    template <typename GuardType, typename EnableTxFn>
    void
    wait (GuardType &g, const EnableTxFn &enable_tx_interrupt) noexcept
        TA_REQ (g)
    {
      (void)g;
      (void)enable_tx_interrupt;
      arch::yield ();
    }
  };

  // Default lock policy; its interpretation belongs to guard and SyncPolicy.
  struct default_lock_policy
  {
  };

  // Delegate for lock Holding assertions.
  template <typename LockType>
  static void
  assert_held (LockType &lck) noexcept TA_ASSERT (lck)
  {
    (void)lck;
  }
};

} // namespace uart

#endif // LIB_UART_SYNC_H
