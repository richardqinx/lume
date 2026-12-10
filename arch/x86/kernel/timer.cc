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
// x86-64 TSC timebase initialization and hardware one-shot timer dispatcher.

#include <lume/arch_cpu.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>
#include <lume/time.h>
#include <lume/timer.h>

namespace
{

constinit const x86_timer_hw_ops *g_hw_ops = nullptr;
constinit bool g_usermode_rdtsc_allowed = false;

} // namespace

void
x86_timer_register_hw_ops (const x86_timer_hw_ops *ops) noexcept
{
  LX_ASSERT (ops != nullptr && ops->set_oneshot != nullptr
             && ops->stop != nullptr && ops->shutdown != nullptr);
  g_hw_ops = ops;
}

void
x86_timer_init_early (uint64_t tsc_freq_hz,
                      bool usermode_rdtsc_allowed) noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  g_usermode_rdtsc_allowed = usermode_rdtsc_allowed;
  time_init_early (tsc_freq_hz, arch_raw_ticks ());
}

void
arch_timer_set_oneshot (int64_t raw_deadline) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (g_hw_ops != nullptr);
  g_hw_ops->set_oneshot (raw_deadline);
}

void
arch_timer_stop () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (g_hw_ops != nullptr);
  g_hw_ops->stop ();
}

void
arch_timer_shutdown () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (g_hw_ops != nullptr);
  g_hw_ops->shutdown ();
}

bool
arch_usermode_can_read_ticks () noexcept
{
  return g_usermode_rdtsc_allowed;
}

void
x86_timer_irq_handler () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  timer_tick_hard_irq ();
}
