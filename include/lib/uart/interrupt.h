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
 * Adapted from Fuchsia Zircon's lib/uart/interrupt.h (BSD-style license).
 */
// RX and TX interrupt callback handles passed to UART IRQ handlers.

#ifndef LIB_UART_INTERRUPT_H
#define LIB_UART_INTERRUPT_H

#include <ktl/utility.h>
#include <lume/thread_annotations.h>

namespace uart
{

// Rx IRQ Handler's will be provided an instance of this class, providing the
// thread requirements for calling each of the supported APIs. The
// synchronization cannot be enforced directly as a protected object since the
// `Lock` encompasses more than the uart itself in some environments.
template <typename Lock, typename Reader, typename Disabler> class rx_interrupt
{
public:
  rx_interrupt (Lock &lck, Reader reader, Disabler disabler) noexcept
      : m_lock (lck), m_reader (ktl::move (reader)),
        m_disabler (ktl::move (disabler))
  {
  }

  // Returns characters from performing one read operation from the uart.
  auto
  read_char () TA_REQ (m_lock)
  {
    return m_reader ();
  }

  // Mask RX IRQ and terminate the loop, even if we could still read more
  // characters from the uart. Usually means that the buffer where characters
  // are being written is full.
  auto
  disable_interrupt () TA_REQ (m_lock)
  {
    return m_disabler ();
  }

  // In some cases it is desirable to control the locking sequence. Some of
  // these cases involve making sure certain TOCTOU operations do not leave the
  // uart in an invalid state.
  Lock &
  lock () noexcept TA_RET_CAP (m_lock)
  {
    return m_lock;
  }

private:
  Lock &m_lock;
  Reader m_reader;
  Disabler m_disabler;
};

// Tx IRQ Handler's will be provided an instance of this class, providing the
// thread requirements for calling each of the supported APIs. The
// synchronization cannot be enforced directly as a protected object since the
// `Lock` encompasses more than the uart itself in some environments.
template <typename Lock, typename Waiter, typename Disabler> class tx_interrupt
{
public:
  tx_interrupt (Lock &lck, Waiter &w, Disabler disabler) noexcept
      : m_lock (lck), m_waiter (w), m_disabler (ktl::move (disabler))
  {
  }

  // Notifies blocked threads, that there is space available in the uart TX
  // Fifo.
  auto
  notify () TA_EXCL (m_lock)
  {
    return m_waiter.wake ();
  }

  // Disables TX IRQ, usually done when the TX HW Fifo is not empty, such that
  // we can efficiently write larger chunks of data without having to block on
  // individual characters.
  auto
  disable_interrupt () TA_REQ (m_lock)
  {
    return m_disabler ();
  }

  Lock &
  lock () noexcept TA_RET_CAP (m_lock)
  {
    return m_lock;
  }

private:
  Lock &m_lock;
  Waiter &m_waiter;
  Disabler m_disabler;
};

} // namespace uart

#endif // LIB_UART_INTERRUPT_H
