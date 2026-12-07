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
struct unsynchronized_policy
{
  template <typename MemberOf> struct TA_CAP ("uart") lock
  {
    constexpr lock () = default;
  };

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

  struct default_lock_policy
  {
  };

  template <typename LockType>
  static void
  assert_held (LockType &lck) noexcept TA_ASSERT (lck)
  {
    (void)lck;
  }
};

} // namespace uart

#endif // LIB_UART_SYNC_H
