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
// x86-64 synchronized RDTSC reads and LAPIC/HPET hardware timer driver hooks.

#ifndef ARCH_X86_TIMER_OPS_H
#define ARCH_X86_TIMER_OPS_H

#include <stdint.h>

#include <lume/arch_timer.h>

template <uint8_t Flags>
[[nodiscard]] inline int64_t
arch_raw_ticks_sync () noexcept
{
  // LFENCE serializes RDTSC with respect to preceding loads/stores (and with
  // trailing LFENCE prevents subsequent loads from executing before RDTSC).
  constexpr uint8_t after_mask
      = TICKS_SYNC_AFTER_PREV_LOADS | TICKS_SYNC_AFTER_PREV_STORES;
  if constexpr ((Flags & after_mask) != 0)
    {
      __asm__ __volatile__ ("lfence" ::: "memory");
    }

  uint32_t lo = 0;
  uint32_t hi = 0;
  __asm__ __volatile__ ("rdtsc" : "=a"(lo), "=d"(hi));

  constexpr uint8_t before_mask
      = TICKS_SYNC_BEFORE_NEXT_LOADS | TICKS_SYNC_BEFORE_NEXT_STORES;
  if constexpr ((Flags & before_mask) != 0)
    {
      __asm__ __volatile__ ("lfence" ::: "memory");
    }

  const uint64_t ticks = (static_cast<uint64_t> (hi) << 32) | lo;
  return static_cast<int64_t> (ticks);
}

// Hardware one-shot backend vtable registered by the x86 LAPIC (TSC-Deadline
// or APIC one-shot) / HPET platform driver during early bringup.
struct x86_timer_hw_ops
{
  void (*set_oneshot) (int64_t raw_deadline) noexcept;
  void (*stop) () noexcept;
  void (*shutdown) () noexcept;
};

// Registers the active x86 hardware one-shot timer backend (e.g. LAPIC).
void x86_timer_register_hw_ops (const x86_timer_hw_ops *ops) noexcept;

// Early BSP initialization once invariant TSC frequency is calibrated via
// CPUID 0x15/0x16, HPET, or PIT.
void x86_timer_init_early (uint64_t tsc_freq_hz,
                           bool usermode_rdtsc_allowed) noexcept;

// Local APIC timer interrupt entry invoked by the x86 IDT dispatcher.
void x86_timer_irq_handler () noexcept;

#endif // ARCH_X86_TIMER_OPS_H
