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
// Machine-independent inter-processor interrupt (IPI) send and local dispatch.

#include <lume/ipi.h>

#include <ktl/bit.h>
#include <lume/assert.h>
#include <lume/compiler.h>
#include <lume/cpu_local.h>
#include <lume/timer.h>

LX_WEAK void
pmap_tlb_shootdown_ipi () noexcept
{
}

LX_WEAK void
pmap_sync_icache_ipi () noexcept
{
}

void
ipi_send (const cpu_set &targets, ipi_reason reason) noexcept
{
  if (targets.empty ())
    {
      return;
    }
  arch_send_ipi (targets, reason);
}

void
ipi_send_cpu (cpu_id_t cpu, ipi_reason reason) noexcept
{
  LX_DEBUG_ASSERT (cpu < MAX_CPUS);
  arch_send_ipi (cpu_set::single (cpu), reason);
}

void
ipi_handle_local () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_DEBUG_ASSERT (in_hard_irq ());

  cpu_local *self = cur_cpu ();

  while (true)
    {
      uint32_t pending
          = self->ipi_pending.exchange (0, ktl::memory_order_acq_rel);
      if (pending == 0)
        {
          break;
        }

      while (pending != 0)
        {
          const uint32_t bit
              = static_cast<uint32_t> (ktl::countr_zero (pending));
          pending &= (pending - 1);

          switch (static_cast<ipi_reason> (bit))
            {
            case ipi_reason::RESCHEDULE:
              // Reprogram local one-shot timer in case a remote CPU inserted an
              // earlier deadline or migrated timers onto this CPU.
              if (self->timer_q != nullptr)
                {
                  timer_reprogram_local_hw ();
                }
              self->resched_flags.fetch_or (
                  static_cast<uint32_t> (resched_bits::IPI),
                  ktl::memory_order_release);
              self->note_quiescent_state ();
              break;

            case ipi_reason::TLB_SHOOTDOWN:
              pmap_tlb_shootdown_ipi ();
              break;

            case ipi_reason::SYNC_ICACHE:
              arch_sync_icache_local ();
              pmap_sync_icache_ipi ();
              break;

            case ipi_reason::HALT:
              arch_cpu_halt_offline ();

            default:
              LX_PANIC ("ipi_handle_local: unknown ipi_reason bit %u", bit);
            }
        }
    }
}
