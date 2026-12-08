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

#ifndef LUME_SPIN_LOCK_H
#define LUME_SPIN_LOCK_H

#include <stdint.h>

#include <ktl/atomic.h>
#include <lume/arch_cpu.h>
#include <lume/context.h>
#include <lume/thread_annotations.h>

// Hard-IRQ-safe FIFO ticket spinlock (usable in THREAD, PREEMPT_DISABLED, and
// HARD_IRQ contexts; forbidden in PANIC/NMI).
class TA_CAP ("irq_spin_lock") irq_spin_lock
{
public:
  constexpr irq_spin_lock () noexcept = default;
  irq_spin_lock (const irq_spin_lock &) = delete;
  irq_spin_lock &operator= (const irq_spin_lock &) = delete;

  [[nodiscard]] arch_irq_state_t acquire () noexcept TA_ACQ ();
  [[nodiscard]] bool try_acquire (arch_irq_state_t &out_state) noexcept
      TA_TRY_ACQ (true);
  void release (arch_irq_state_t state) noexcept TA_REL ();

  // Scheduler / sleep-handoff helpers: keep local hardware IRQs strictly
  // masked when acquiring or releasing intermediate locks while holding
  // rq->lock.
  void acquire_irqs_disabled () noexcept TA_ACQ ();
  void release_keep_irqs_disabled () noexcept TA_REL ();

  [[nodiscard]] bool is_held () const noexcept;
  void assert_held () const noexcept TA_ASSERT ();

private:
  ktl::atomic<uint32_t> m_next_ticket{ 0 };
  ktl::atomic<uint32_t> m_serving_ticket{ 0 };
};

class TA_SCOPED_CAP irq_spin_lock_guard
{
public:
  [[nodiscard]] explicit irq_spin_lock_guard (irq_spin_lock *lock) noexcept
      TA_ACQ (lock)
      : m_lock (lock), m_irq_state (m_lock->acquire ())
  {
  }

  ~irq_spin_lock_guard () noexcept TA_REL () { release (); }

  void
  release () noexcept TA_REL ()
  {
    if (m_lock != nullptr)
      {
        m_lock->release (m_irq_state);
        m_lock = nullptr;
      }
  }

  irq_spin_lock_guard (const irq_spin_lock_guard &) = delete;
  irq_spin_lock_guard &operator= (const irq_spin_lock_guard &) = delete;
  irq_spin_lock_guard (irq_spin_lock_guard &&) = delete;
  irq_spin_lock_guard &operator= (irq_spin_lock_guard &&) = delete;

private:
  irq_spin_lock *m_lock;
  arch_irq_state_t m_irq_state;
};

// Preemption-disabling FIFO ticket spinlock (usable in THREAD and
// PREEMPT_DISABLED contexts; strictly forbidden in HARD_IRQ and PANIC/NMI).
// Keeps local hardware IRQs enabled so TLB shootdown IPIs remain serviceable.
// Use with kbl::auto_lock<spin_lock> for RAII locking.
class TA_CAP ("spin_lock") spin_lock
{
public:
  constexpr spin_lock () noexcept = default;
  spin_lock (const spin_lock &) = delete;
  spin_lock &operator= (const spin_lock &) = delete;

  void acquire () noexcept TA_ACQ ();
  [[nodiscard]] bool try_acquire () noexcept TA_TRY_ACQ (true);
  void release () noexcept TA_REL ();

  [[nodiscard]] bool is_held () const noexcept;
  void assert_held () const noexcept TA_ASSERT ();

private:
  ktl::atomic<uint32_t> m_next_ticket{ 0 };
  ktl::atomic<uint32_t> m_serving_ticket{ 0 };
};

#endif // LUME_SPIN_LOCK_H
