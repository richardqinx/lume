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
// RISC-V64 synchronized rdtime counter reads and Sstc/SBI timer driver hooks.

#ifndef ARCH_RISCV_TIMER_OPS_H
#define ARCH_RISCV_TIMER_OPS_H

#include <stdint.h>

#include <lume/arch_timer.h>

template <uint8_t Flags>
[[nodiscard]] inline int64_t
arch_raw_ticks_sync () noexcept
{
  // Per RISC-V Unprivileged ISA CSR Access Ordering, reading the `time` CSR
  // is modeled as a device input ("i") operation.
  constexpr uint8_t after_both
      = TICKS_SYNC_AFTER_PREV_LOADS | TICKS_SYNC_AFTER_PREV_STORES;
  if constexpr ((Flags & after_both) == after_both)
    {
      __asm__ __volatile__ ("fence rw, i" ::: "memory");
    }
  else if constexpr ((Flags & TICKS_SYNC_AFTER_PREV_LOADS) != 0)
    {
      __asm__ __volatile__ ("fence r, i" ::: "memory");
    }
  else if constexpr ((Flags & TICKS_SYNC_AFTER_PREV_STORES) != 0)
    {
      __asm__ __volatile__ ("fence w, i" ::: "memory");
    }

  uint64_t ticks = 0;
  __asm__ __volatile__ ("rdtime %0" : "=r"(ticks));

  constexpr uint8_t before_both
      = TICKS_SYNC_BEFORE_NEXT_LOADS | TICKS_SYNC_BEFORE_NEXT_STORES;
  if constexpr ((Flags & before_both) == before_both)
    {
      __asm__ __volatile__ ("fence i, rw" ::: "memory");
    }
  else if constexpr ((Flags & TICKS_SYNC_BEFORE_NEXT_LOADS) != 0)
    {
      __asm__ __volatile__ ("fence i, r" ::: "memory");
    }
  else if constexpr ((Flags & TICKS_SYNC_BEFORE_NEXT_STORES) != 0)
    {
      __asm__ __volatile__ ("fence i, w" ::: "memory");
    }

  return static_cast<int64_t> (ticks);
}

// Early BSP initialization called by platform/FDT bringup once
// timebase-frequency and Sstc/Zicntr extensions are probed.
void riscv_timer_init_early (uint64_t freq_hz, bool has_sstc,
                             bool has_zicntr) noexcept;

// S-mode supervisor timer interrupt handler invoked by the RISC-V trap vector.
void riscv_timer_irq_handler () noexcept;

#endif // ARCH_RISCV_TIMER_OPS_H
