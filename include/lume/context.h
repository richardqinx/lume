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
// Kernel execution context queries, preemption control, and grace periods.

#ifndef LUME_CONTEXT_H
#define LUME_CONTEXT_H

#include <stdint.h>

#include <lume/cpu_local.h>

struct task_struct;

// Returns the task currently executing on this CPU (or nullptr during early
// single-CPU boot before cpu_mark_online () installs idle_task).
[[nodiscard]] task_struct *current () noexcept;

// Increments / decrements the current task's preemption disable depth.
// Safe to call in early boot (IRQs disabled, current () == nullptr) as a
// no-op, and in HARD_IRQ (strictly paired within the same interrupt frame).
void preempt_disable () noexcept;
void preempt_enable () noexcept;

// Decrements preemption depth without triggering deferred rescheduling.
// Used when releasing intermediate locks during sleep/scheduler handoff.
void preempt_enable_no_resched () noexcept;

// Returns current preemption disable count (0 during early boot).
[[nodiscard]] uint32_t preempt_count () noexcept;

// Returns true iff preemption is currently allowed (not in HARD_IRQ, IRQs
// enabled, and preempt_count == 0).
[[nodiscard]] bool is_preemptible () noexcept;

// Returns true iff the caller is in THREAD context and permitted to block.
[[nodiscard]] bool can_sleep () noexcept;

// Waits until every online CPU has passed through at least one quiescent state
// (or transitioned OFFLINE), guaranteeing all pre-existing PREEMPT_DISABLED
// critical sections and HARD_IRQ top halves have completed.
// Caller MUST be in THREAD context (can_sleep () == true).
void synchronize_preempt () noexcept;

// Weak scheduler hooks overridden once the scheduler subsystem is linked.
void sched_preempt () noexcept;
void sched_yield_for_grace_period () noexcept;

// RAII scope disabling preemption on the current task.
class preempt_guard
{
public:
  [[nodiscard]] explicit preempt_guard () noexcept { preempt_disable (); }

  ~preempt_guard () noexcept { release (); }

  void
  release () noexcept
  {
    if (m_active)
      {
        m_active = false;
        preempt_enable ();
      }
  }

  preempt_guard (const preempt_guard &) = delete;
  preempt_guard &operator= (const preempt_guard &) = delete;
  preempt_guard (preempt_guard &&) = delete;
  preempt_guard &operator= (preempt_guard &&) = delete;

private:
  bool m_active = true;
};

#endif // LUME_CONTEXT_H
