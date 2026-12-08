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
// Host pthread-backed implementation of Lume's arch_cpu.h contract for
// ASan/UBSan/TSan concurrency verification.

#include "arch_host.h"

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

#include <ktl/atomic.h>
#include <ktl/bit.h>
#include <lume/assert.h>

namespace
{

thread_local cpu_local *t_host_cpu = nullptr;

ktl::atomic<host_ipi_handler_t> g_ipi_handler{ nullptr };
ktl::atomic<uint64_t> g_tlb_flushes{ 0 };
ktl::atomic<uint64_t> g_icache_syncs{ 0 };

void
dispatch_pending_ipis (cpu_local *self) noexcept
{
  if (self == nullptr || self->arch.irqs_disabled)
    {
      return;
    }

  while (true)
    {
      uint32_t bits
          = self->ipi_pending.exchange (0, ktl::memory_order_acq_rel);
      if (bits == 0)
        {
          break;
        }

      // Simulated hard-IRQ context while running the IPI handler.
      self->arch.irqs_disabled = true;
      self->irq_depth++;

      host_ipi_handler_t handler
          = g_ipi_handler.load (ktl::memory_order_acquire);
      while (bits != 0)
        {
          const uint32_t bit = static_cast<uint32_t> (ktl::countr_zero (bits));
          bits &= (bits - 1);
          if (handler != nullptr)
            {
              handler (self, static_cast<ipi_reason> (bit));
            }
        }

      self->irq_depth--;
      self->arch.irqs_disabled = false;
    }
}

} // namespace

extern "C" void
lume_panic (const char *fmt, ...)
{
  fprintf (stderr, "HOST PANIC: %s\n", fmt != nullptr ? fmt : "(null)");
  abort ();
}

extern "C" void
lume_assert_fail (const char *file, int line, const char *expr)
{
  fprintf (stderr, "HOST ASSERT FAIL: %s:%d: %s\n", file, line, expr);
  abort ();
}

extern "C" void
lume_assert_fail_msg (const char *file, int line, const char *expr,
                      const char *fmt, ...)
{
  fprintf (stderr, "HOST ASSERT FAIL: %s:%d: %s (%s)\n", file, line, expr,
           fmt != nullptr ? fmt : "");
  abort ();
}

void
host_set_ipi_handler (host_ipi_handler_t handler) noexcept
{
  g_ipi_handler.store (handler, ktl::memory_order_release);
}

void
host_enable_irqs () noexcept
{
  LX_ASSERT (t_host_cpu != nullptr);
  t_host_cpu->arch.irqs_disabled = false;
  dispatch_pending_ipis (t_host_cpu);
}

void
host_enter_hard_irq () noexcept
{
  LX_ASSERT (t_host_cpu != nullptr);
  t_host_cpu->arch.irqs_disabled = true;
  t_host_cpu->irq_depth++;
}

void
host_exit_hard_irq () noexcept
{
  LX_ASSERT (t_host_cpu != nullptr && t_host_cpu->irq_depth > 0);
  t_host_cpu->irq_depth--;
}

uint64_t
host_tlb_flush_count () noexcept
{
  return g_tlb_flushes.load (ktl::memory_order_acquire);
}

uint64_t
host_icache_sync_count () noexcept
{
  return g_icache_syncs.load (ktl::memory_order_acquire);
}

arch_irq_state_t
arch_irq_save () noexcept
{
  if (t_host_cpu == nullptr)
    {
      return 1;
    }
  const bool prev = t_host_cpu->arch.irqs_disabled;
  t_host_cpu->arch.irqs_disabled = true;
  return prev ? 1 : 0;
}

void
arch_irq_restore (arch_irq_state_t state) noexcept
{
  if (t_host_cpu == nullptr)
    {
      return;
    }
  t_host_cpu->arch.irqs_disabled = (state != 0);
  if (!t_host_cpu->arch.irqs_disabled)
    {
      dispatch_pending_ipis (t_host_cpu);
    }
}

bool
arch_irqs_disabled () noexcept
{
  if (t_host_cpu == nullptr)
    {
      return true;
    }
  return t_host_cpu->arch.irqs_disabled;
}

void
arch_set_cur_cpu (cpu_local *cpu) noexcept
{
  t_host_cpu = cpu;
  if (cpu != nullptr)
    {
      cpu->arch.pthread_tag = reinterpret_cast<uintptr_t> (pthread_self ());
    }
}

cpu_local *
arch_cur_cpu () noexcept
{
  return t_host_cpu;
}

uint32_t
arch_cur_irq_depth () noexcept
{
  return (t_host_cpu != nullptr) ? t_host_cpu->irq_depth : 0;
}

cpu_id_t
arch_cur_cpu_id_raw () noexcept
{
  return (t_host_cpu != nullptr) ? t_host_cpu->cpu_id : CPU_ID_INVALID;
}

task_struct *
arch_cur_task () noexcept
{
  return (t_host_cpu != nullptr)
             ? t_host_cpu->current_task.load (ktl::memory_order_relaxed)
             : nullptr;
}

void
arch_pause () noexcept
{
  dispatch_pending_ipis (t_host_cpu);
  sched_yield ();
}

void
arch_flush_tlb_all () noexcept
{
  g_tlb_flushes.fetch_add (1, ktl::memory_order_release);
}

void
arch_sync_icache_local () noexcept
{
  g_icache_syncs.fetch_add (1, ktl::memory_order_release);
}

void
arch_sync_icache_page (vm_page *) noexcept
{
  g_icache_syncs.fetch_add (1, ktl::memory_order_release);
}

void
arch_send_ipi (const cpu_set &targets, ipi_reason reason) noexcept
{
  const uint32_t mask = uint32_t{ 1 } << static_cast<uint32_t> (reason);
  targets.for_each (
      [mask] (cpu_id_t id) noexcept
        {
          cpu_local *dst = cpu_by_id (id);
          // Safe no-op for absent/offline targets; touches ONLY Zone 1!
          if (dst->state.load (ktl::memory_order_acquire)
              == cpu_state::OFFLINE)
            {
              return;
            }
          dst->ipi_pending.fetch_or (mask, ktl::memory_order_release);
        });
}

task_struct *
arch_context_switch (task_struct *prev, task_struct *) noexcept
{
  return prev;
}

[[noreturn]] void
arch_cpu_halt_offline () noexcept
{
  pthread_exit (nullptr);
}
