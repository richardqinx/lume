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

// Real spinlocks/context plus pthread condition variables for PMM sleepers.

#include "pmm_host.h"

#include <pthread.h>

#include "arch_host.h"
#include <sys/mman.h>
#include <lume/task.h>
#include <uvm/physmap.h>

namespace
{

// Mappings are immutable while workers run; per-domain wait admission below
// mirrors a scheduler wait_queue without replacing production spinlocks.
constinit ktl::array<pmm_host_segment, 3> g_segments{};

// One mutex/condition pair serializes enqueue-before-unlock and broadcast.
struct waiter
{
  pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
};

constinit ktl::array<waiter, MAX_NUMA_DOMAINS> g_waiters{};
constinit ktl::array<kbl::lazy_init<task_struct, kbl::lazy_init_check::NONE>,
                     MAX_CPUS>
    g_tasks;

} // namespace

extern atomic_cpu_set g_online_cpus;

// ---- Simulated CPU ownership and RAM mapping lifetime ----

void
pmm_host_bind_cpu (cpu_id_t id) noexcept
{
  cpu_local *cpu = cpu_by_id (id);
  cpu->cpu_id = id;
  cpu->current_task.store (&g_tasks[id].get (), ktl::memory_order_relaxed);
  cpu->irq_depth = 0;
  arch_set_cur_cpu (cpu);
  cpu->state.store (cpu_state::ONLINE, ktl::memory_order_release);
  g_online_cpus.set_bit (id);
  host_enable_irqs ();
}

void
pmm_host_leave_cpu () noexcept
{
  cpu_local *cpu = arch_cur_cpu ();
  LX_ASSERT (cpu != nullptr && preempt_count () == 0);
  cpu->state.store (cpu_state::OFFLINE, ktl::memory_order_release);
  g_online_cpus.clear_bit (cpu->cpu_id);
  arch_set_cur_cpu (nullptr);
}

lx_status_t
pmm_host_init () noexcept
{
  constexpr ktl::array<uintptr_t, 3> bases
      = { 0x400000, 0x2400000, 0x5000000 };
  for (size_t i = 0; i < g_segments.size (); ++i)
    {
      void *p = mmap (nullptr, 16 * 1024 * 1024, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
      if (p == MAP_FAILED)
        {
          pmm_host_shutdown ();
          return LX_ERR_NO_MEMORY;
        }
      g_segments[i] = { paddr_t{ bases[i] }, 16 * 1024 * 1024, p };
    }

  for (auto &task : g_tasks)
    {
      task.initialize ();
    }

  pmm_host_bind_cpu (0);
  pmm_reset_for_boot ();
  return LX_OK;
}

void
pmm_host_shutdown () noexcept
{
  for (pmm_host_segment &s : g_segments)
    {
      if (s.mapping != nullptr)
        {
          LX_ASSERT (munmap (s.mapping, s.size) == 0);
          s.mapping = nullptr;
        }
    }
}

ktl::span<const pmm_host_segment>
pmm_host_segments () noexcept
{
  return g_segments;
}

lx_status_t
pmm_host_add_ram (pmm_boot_map &map) noexcept
{
  for (const pmm_host_segment &s : g_segments)
    {
      lx_status_t status = map.add_ram (s.base, s.size);
      if (status != LX_OK)
        {
          return status;
        }
    }

  return LX_OK;
}

// ---- Host direct-map backend ----

void
arch_physmap_init (uintptr_t base, size_t size) noexcept
{
  LX_ASSERT (base != 0 && size != 0 && base <= UINTPTR_MAX - (size - 1));
  for (const pmm_host_segment &segment : g_segments)
    {
      LX_ASSERT (segment.mapping == nullptr);
    }
  g_segments[0] = { paddr_t{ 0 }, size, reinterpret_cast<void *> (base) };
}

void *
phys_to_virt (paddr_t pa) noexcept
{
  for (const pmm_host_segment &s : g_segments)
    {
      if (pa.value () >= s.base.value ()
          && pa.value () - s.base.value () < s.size)
        {
          return static_cast<uint8_t *> (s.mapping)
                 + (pa.value () - s.base.value ());
        }
    }

  LX_PANIC ("physical address outside host RAM");
}

paddr_t
virt_to_phys (const void *ptr) noexcept
{
  const uintptr_t address = reinterpret_cast<uintptr_t> (ptr);
  for (const pmm_host_segment &s : g_segments)
    {
      const uintptr_t base = reinterpret_cast<uintptr_t> (s.mapping);
      if (address >= base && address - base < s.size)
        {
          return paddr_t{ s.base.value () + address - base };
        }
    }

  LX_PANIC ("virtual address outside host RAM");
}

// ---- Strong wait-queue hooks for exhaustion tests ----

void
pmm_wait_for_pages_unlock (pmm_domain *dom) noexcept
{
  waiter &w = g_waiters[static_cast<size_t> (dom - g_pmm_domains.data ())];

  // Hold wait admission while releasing 4b2. A freer cannot broadcast in
  // the gap before cond_wait atomically enrolls this thread and drops mutex.
  LX_ASSERT (pthread_mutex_lock (&w.mutex) == 0);
  dom->lock.release ();
  LX_ASSERT (can_sleep ());
  LX_ASSERT (pthread_cond_wait (&w.cond, &w.mutex) == 0);
  LX_ASSERT (pthread_mutex_unlock (&w.mutex) == 0);
}

void
pmm_wake_page_waiters (pmm_domain *dom) noexcept
{
  waiter &w = g_waiters[static_cast<size_t> (dom - g_pmm_domains.data ())];
  LX_ASSERT (pthread_mutex_lock (&w.mutex) == 0);
  LX_ASSERT (pthread_cond_broadcast (&w.cond) == 0);
  LX_ASSERT (pthread_mutex_unlock (&w.mutex) == 0);
}
