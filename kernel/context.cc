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

#include <lume/context.h>

#include <ktl/array.h>
#include <lume/assert.h>
#include <lume/compiler.h>
#include <lume/task.h>

namespace
{

constexpr uint32_t IPI_NUDGE_INTERVAL_MASK = 63u;

} // namespace

task_struct *
current () noexcept
{
  return arch_cur_task ();
}

uint32_t
preempt_count () noexcept
{
  const task_struct *t = current ();
  return (t != nullptr) ? t->preempt_count : 0;
}

bool
cur_cpu_preempt_disabled_debug () noexcept
{
  return preempt_count () > 0;
}

void
preempt_disable () noexcept
{
  task_struct *t = current ();
  if (t == nullptr) [[unlikely]]
    {
      // Permitted only during early single-CPU boot with local IRQs masked
      // before cpu_mark_online () installs idle_task.
      LX_DEBUG_ASSERT (arch_irqs_disabled ());
      return;
    }
  t->preempt_count++;
  LX_BARRIER ();
}

void
preempt_enable_no_resched () noexcept
{
  task_struct *t = current ();
  if (t == nullptr) [[unlikely]]
    {
      LX_DEBUG_ASSERT (arch_irqs_disabled ());
      return;
    }
  LX_BARRIER ();
  LX_DEBUG_ASSERT (t->preempt_count > 0);
  t->preempt_count--;
  LX_BARRIER ();
}

void
preempt_enable () noexcept
{
  task_struct *t = current ();
  if (t == nullptr) [[unlikely]]
    {
      LX_DEBUG_ASSERT (arch_irqs_disabled ());
      return;
    }
  LX_BARRIER ();
  LX_DEBUG_ASSERT (t->preempt_count > 0);
  const uint32_t next = --t->preempt_count;
  LX_BARRIER ();

  if (next == 0 && !in_hard_irq () && !arch_irqs_disabled ())
    {
      // Reading resched_flags via cur_cpu_id_unsafe () after next == 0 is
      // race-safe: migrating implies a reschedule already ran on the old CPU,
      // and checking the new CPU's resched_flags is harmless.
      const cpu_local *cpu = cpu_by_id (cur_cpu_id_unsafe ());
      if (cpu->resched_flags.load (ktl::memory_order_acquire) != 0)
        {
          sched_preempt ();
        }
    }
}

bool
is_preemptible () noexcept
{
  return !in_hard_irq () && !arch_irqs_disabled () && preempt_count () == 0;
}

bool
can_sleep () noexcept
{
  const task_struct *t = current ();
  return t != nullptr && !in_hard_irq () && !arch_irqs_disabled ()
         && t->preempt_count == 0;
}

LX_WEAK void
sched_preempt () noexcept
{
}

LX_WEAK void
sched_yield_for_grace_period () noexcept
{
  arch_pause ();
}

void
synchronize_preempt () noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());

  // Record a local quiescent state on the caller's CPU and capture its ID
  // without migration. Because the caller is in THREAD context, our own CPU is
  // trivially quiescent right now (which also prevents self-deadlock on 1-CPU
  // systems).
  cpu_id_t self_id = CPU_ID_INVALID;
  {
    const arch_irq_state_t irq_state = arch_irq_save ();
    cpu_local *self = cur_cpu ();
    self->note_quiescent_state ();
    self_id = self->cpu_id;
    arch_irq_restore (irq_state);
  }

  cpu_set pending = cpu_online_snapshot (ktl::memory_order_acquire);
  pending.clear (self_id);
  if (pending.empty ())
    {
      return;
    }

  ktl::array<uint64_t, MAX_CPUS> snap_qs{};
  pending.for_each (
      [&snap_qs] (cpu_id_t id) noexcept
        {
          snap_qs[id]
              = cpu_by_id (id)->qs_count.load (ktl::memory_order_acquire);
        });

  uint32_t iter = 0;
  while (!pending.empty ())
    {
      cpu_set completed{};
      pending.for_each (
          [&snap_qs, &completed] (cpu_id_t id) noexcept
            {
              const cpu_local *cpu = cpu_by_id (id);
              const uint64_t cur_qs
                  = cpu->qs_count.load (ktl::memory_order_acquire);
              if (cur_qs != snap_qs[id]
                  || !cpu->is_online (ktl::memory_order_acquire))
                {
                  completed.set (id);
                }
            });

      completed.for_each ([&pending] (cpu_id_t id) noexcept
                            { pending.clear (id); });

      if (pending.empty ())
        {
          break;
        }

      // Periodically nudge remaining CPUs (e.g., halted in idle wfi/hlt) with
      // a RESCHEDULE IPI so they wake and call note_quiescent_state ().
      if ((iter & IPI_NUDGE_INTERVAL_MASK) == 0)
        {
          arch_send_ipi (pending, ipi_reason::RESCHEDULE);
        }
      iter++;

      sched_yield_for_grace_period ();
    }
}
