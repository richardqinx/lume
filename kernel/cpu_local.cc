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
// Layer 1 static Per-CPU storage and registration lifecycle.

#include <lume/cpu_local.h>

#include <ktl/array.h>
#include <lume/assert.h>
#include <lume/compiler.h>

alignas (CACHE_LINE_SIZE) constinit ktl::array<cpu_local, MAX_CPUS> g_cpus{};
constinit ktl::atomic<uint32_t> g_cpu_count{ 0 };
constinit atomic_cpu_set g_online_cpus{};

// Weak default until the execution-context layer provides preempt_count.
LX_WEAK bool
cur_cpu_preempt_disabled_debug () noexcept
{
  return false;
}

uint32_t
cpu_count () noexcept
{
  return g_cpu_count.load (ktl::memory_order_acquire);
}

cpu_local *
cpu_by_id (cpu_id_t id) noexcept
{
  LX_DEBUG_ASSERT (id < MAX_CPUS);
  return &g_cpus[id];
}

cpu_set
cpu_online_snapshot (ktl::memory_order order) noexcept
{
  return g_online_cpus.snapshot (order);
}

void
cpu_init_boot () noexcept
{
  g_cpus[0].cpu_id = 0;
  g_cpus[0].irq_depth = 0;
  arch_set_cur_cpu (&g_cpus[0]);

  LX_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (g_cpu_count.load (ktl::memory_order_relaxed) == 0);
  g_cpu_count.store (1, ktl::memory_order_release);
}

void
cpu_publish_registered (cpu_local *cpu, const cpu_subsystems &subs) noexcept
{
  LX_ASSERT (cpu != nullptr);
  LX_ASSERT (cpu->state.load (ktl::memory_order_relaxed) == cpu_state::ABSENT);
  LX_ASSERT (subs.idle_task != nullptr && subs.rq != nullptr
             && subs.tlb_slot != nullptr && subs.timer_q != nullptr
             && subs.asid_state != nullptr && subs.slab_cache != nullptr);

  cpu->idle_task = subs.idle_task;
  cpu->rq = subs.rq;
  cpu->tlb_slot = subs.tlb_slot;
  cpu->timer_q = subs.timer_q;
  cpu->asid_state = subs.asid_state;
  cpu->slab_cache = subs.slab_cache;

  // Single release publication edge pairing with the target CPU's acquire load
  // in cpu_mark_online ().
  cpu->state.store (cpu_state::REGISTERED, ktl::memory_order_release);
}

cpu_local *
cpu_register_ap (const cpu_subsystems &subs) noexcept
{
  const uint32_t id = g_cpu_count.load (ktl::memory_order_relaxed);
  LX_ASSERT (id >= 1 && id < MAX_CPUS);

  cpu_local *cpu = &g_cpus[id];
  cpu->cpu_id = id;
  cpu->irq_depth = 0;

  cpu_publish_registered (cpu, subs);
  g_cpu_count.store (id + 1, ktl::memory_order_release);
  return cpu;
}
