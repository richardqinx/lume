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
// Host implementation of arch_timer.h supporting virtual and real clocks.

#include "timer_host.h"
#include "arch_host.h"

#include <time.h>

#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lume/arch_cpu.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/time.h>
#include <lume/timer.h>

namespace
{

struct host_hw_timer
{
  ktl::atomic<int64_t> deadline{ TIME_INFINITE };
  ktl::atomic<bool> armed{ false };
  ktl::atomic<uint64_t> set_count{ 0 };
  ktl::atomic<uint64_t> stop_count{ 0 };
  ktl::atomic<uint64_t> shutdown_count{ 0 };
};

ktl::atomic<bool> g_use_virtual{ true };
ktl::atomic<int64_t> g_virtual_ticks{ 0 };
ktl::array<host_hw_timer, MAX_CPUS> g_hw_timers{};

[[nodiscard]] int64_t
read_real_mono_ns () noexcept
{
  struct timespec ts{};
  const int rc = clock_gettime (CLOCK_MONOTONIC, &ts);
  LX_ASSERT (rc == 0);
  return static_cast<int64_t> (ts.tv_sec) * NSEC_PER_SEC
         + static_cast<int64_t> (ts.tv_nsec);
}

} // namespace

void
host_timer_use_virtual_clock (int64_t initial_ticks) noexcept
{
  g_virtual_ticks.store (initial_ticks, ktl::memory_order_release);
  g_use_virtual.store (true, ktl::memory_order_release);
}

void
host_timer_use_real_clock () noexcept
{
  g_use_virtual.store (false, ktl::memory_order_release);
}

void
host_timer_set_virtual_ticks (int64_t ticks) noexcept
{
  g_virtual_ticks.store (ticks, ktl::memory_order_release);
}

void
host_timer_advance_virtual_ticks (int64_t delta) noexcept
{
  g_virtual_ticks.fetch_add (delta, ktl::memory_order_acq_rel);
}

int64_t
host_read_raw_ticks () noexcept
{
  if (g_use_virtual.load (ktl::memory_order_acquire))
    {
      return g_virtual_ticks.load (ktl::memory_order_acquire);
    }
  return read_real_mono_ns ();
}

void
arch_timer_set_oneshot (int64_t raw_deadline) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  const cpu_id_t cid = cur_cpu ()->cpu_id;
  LX_ASSERT (cid < MAX_CPUS);
  g_hw_timers[cid].deadline.store (raw_deadline, ktl::memory_order_release);
  g_hw_timers[cid].armed.store (true, ktl::memory_order_release);
  g_hw_timers[cid].set_count.fetch_add (1, ktl::memory_order_release);
}

void
arch_timer_stop () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  const cpu_id_t cid = cur_cpu ()->cpu_id;
  LX_ASSERT (cid < MAX_CPUS);
  g_hw_timers[cid].deadline.store (TIME_INFINITE, ktl::memory_order_release);
  g_hw_timers[cid].armed.store (false, ktl::memory_order_release);
  g_hw_timers[cid].stop_count.fetch_add (1, ktl::memory_order_release);
}

void
arch_timer_shutdown () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  const cpu_id_t cid = cur_cpu ()->cpu_id;
  LX_ASSERT (cid < MAX_CPUS);
  g_hw_timers[cid].deadline.store (TIME_INFINITE, ktl::memory_order_release);
  g_hw_timers[cid].armed.store (false, ktl::memory_order_release);
  g_hw_timers[cid].shutdown_count.fetch_add (1, ktl::memory_order_release);
}

bool
arch_usermode_can_read_ticks () noexcept
{
  return true;
}

int64_t
host_timer_hw_deadline (cpu_id_t cid) noexcept
{
  LX_ASSERT (cid < MAX_CPUS);
  return g_hw_timers[cid].deadline.load (ktl::memory_order_acquire);
}

bool
host_timer_hw_armed (cpu_id_t cid) noexcept
{
  LX_ASSERT (cid < MAX_CPUS);
  return g_hw_timers[cid].armed.load (ktl::memory_order_acquire);
}

uint64_t
host_timer_hw_set_count (cpu_id_t cid) noexcept
{
  LX_ASSERT (cid < MAX_CPUS);
  return g_hw_timers[cid].set_count.load (ktl::memory_order_acquire);
}

uint64_t
host_timer_hw_stop_count (cpu_id_t cid) noexcept
{
  LX_ASSERT (cid < MAX_CPUS);
  return g_hw_timers[cid].stop_count.load (ktl::memory_order_acquire);
}

uint64_t
host_timer_hw_shutdown_count (cpu_id_t cid) noexcept
{
  LX_ASSERT (cid < MAX_CPUS);
  return g_hw_timers[cid].shutdown_count.load (ktl::memory_order_acquire);
}

void
host_timer_reset_hw_stats (cpu_id_t cid) noexcept
{
  LX_ASSERT (cid < MAX_CPUS);
  g_hw_timers[cid].set_count.store (0, ktl::memory_order_release);
  g_hw_timers[cid].stop_count.store (0, ktl::memory_order_release);
  g_hw_timers[cid].shutdown_count.store (0, ktl::memory_order_release);
}

void
host_timer_fire_irq_on_current_cpu () noexcept
{
  const bool was_disabled = arch_irqs_disabled ();
  host_enter_hard_irq ();
  timer_tick_hard_irq ();
  host_exit_hard_irq ();
  if (!was_disabled)
    {
      host_enable_irqs ();
    }
}
