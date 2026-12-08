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
// Non-sleeping FIFO ticket spinlocks (irq_spin_lock and spin_lock).

#include <lume/spin_lock.h>

#include <lume/assert.h>

namespace
{

void
ticket_lock_acquire (ktl::atomic<uint32_t> &next_ticket,
                     ktl::atomic<uint32_t> &serving_ticket) noexcept
{
  const uint32_t my_ticket
      = next_ticket.fetch_add (1, ktl::memory_order_relaxed);
  while (serving_ticket.load (ktl::memory_order_acquire) != my_ticket)
    {
      arch_pause ();
    }
}

[[nodiscard]] bool
ticket_lock_try_acquire (ktl::atomic<uint32_t> &next_ticket,
                         ktl::atomic<uint32_t> &serving_ticket) noexcept
{
  // Acquire load on serving_ticket establishes happens-before with the
  // previous holder's release store to serving_ticket if the CAS succeeds.
  uint32_t expected = serving_ticket.load (ktl::memory_order_acquire);
  if (next_ticket.load (ktl::memory_order_relaxed) != expected)
    {
      return false;
    }
  return next_ticket.compare_exchange_strong (expected, expected + 1,
                                              ktl::memory_order_relaxed,
                                              ktl::memory_order_relaxed);
}

void
ticket_lock_release (ktl::atomic<uint32_t> &next_ticket,
                     ktl::atomic<uint32_t> &serving_ticket) noexcept
{
  const uint32_t cur = serving_ticket.load (ktl::memory_order_relaxed);
  LX_DEBUG_ASSERT (next_ticket.load (ktl::memory_order_relaxed) != cur);
  serving_ticket.store (cur + 1, ktl::memory_order_release);
}

[[nodiscard]] bool
ticket_lock_is_held (const ktl::atomic<uint32_t> &next_ticket,
                     const ktl::atomic<uint32_t> &serving_ticket) noexcept
{
  return next_ticket.load (ktl::memory_order_relaxed)
         != serving_ticket.load (ktl::memory_order_relaxed);
}

} // namespace

arch_irq_state_t
irq_spin_lock::acquire () noexcept
{
  const arch_irq_state_t state = arch_irq_save ();
  preempt_disable ();
  ticket_lock_acquire (m_next_ticket, m_serving_ticket);
  return state;
}

bool
irq_spin_lock::try_acquire (arch_irq_state_t &out_state) noexcept
{
  const arch_irq_state_t state = arch_irq_save ();
  preempt_disable ();
  if (ticket_lock_try_acquire (m_next_ticket, m_serving_ticket))
    {
      out_state = state;
      return true;
    }
  arch_irq_restore (state);
  preempt_enable ();
  return false;
}

void
irq_spin_lock::release (arch_irq_state_t state) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  ticket_lock_release (m_next_ticket, m_serving_ticket);
  arch_irq_restore (state);
  preempt_enable ();
}

void
irq_spin_lock::acquire_irqs_disabled () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  preempt_disable ();
  ticket_lock_acquire (m_next_ticket, m_serving_ticket);
}

void
irq_spin_lock::release_keep_irqs_disabled () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  ticket_lock_release (m_next_ticket, m_serving_ticket);
  preempt_enable_no_resched ();
}

bool
irq_spin_lock::is_held () const noexcept
{
  return ticket_lock_is_held (m_next_ticket, m_serving_ticket);
}

void
irq_spin_lock::assert_held () const noexcept
{
  LX_DEBUG_ASSERT (is_held ());
}

void
spin_lock::acquire () noexcept
{
  LX_DEBUG_ASSERT (!in_hard_irq ());
  preempt_disable ();
  ticket_lock_acquire (m_next_ticket, m_serving_ticket);
}

bool
spin_lock::try_acquire () noexcept
{
  LX_DEBUG_ASSERT (!in_hard_irq ());
  preempt_disable ();
  if (ticket_lock_try_acquire (m_next_ticket, m_serving_ticket))
    {
      return true;
    }
  preempt_enable ();
  return false;
}

void
spin_lock::release () noexcept
{
  LX_DEBUG_ASSERT (!in_hard_irq ());
  ticket_lock_release (m_next_ticket, m_serving_ticket);
  preempt_enable ();
}

bool
spin_lock::is_held () const noexcept
{
  return ticket_lock_is_held (m_next_ticket, m_serving_ticket);
}

void
spin_lock::assert_held () const noexcept
{
  LX_DEBUG_ASSERT (is_held ());
}
