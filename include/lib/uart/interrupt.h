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

template <typename Lock, typename Reader, typename Disabler> class rx_interrupt
{
public:
  rx_interrupt (Lock &lck, Reader reader, Disabler disabler) noexcept
      : m_lock (lck), m_reader (ktl::move (reader)),
        m_disabler (ktl::move (disabler))
  {
  }

  auto
  read_char () TA_REQ (m_lock)
  {
    return m_reader ();
  }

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
  Reader m_reader;
  Disabler m_disabler;
};

template <typename Lock, typename Waiter, typename Disabler> class tx_interrupt
{
public:
  tx_interrupt (Lock &lck, Waiter &w, Disabler disabler) noexcept
      : m_lock (lck), m_waiter (w), m_disabler (ktl::move (disabler))
  {
  }

  auto
  notify () TA_EXCL (m_lock)
  {
    return m_waiter.wake ();
  }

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
