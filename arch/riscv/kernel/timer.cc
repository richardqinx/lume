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
// RISC-V64 Sstc / SBI one-shot timer driver.

#include <arch/sbi.h>
#include <lume/arch_cpu.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>
#include <lume/time.h>
#include <lume/timer.h>

namespace
{

constexpr uintptr_t RISCV_SIE_STIE = uintptr_t{ 1 } << 5;

constinit bool g_has_sstc = false;
constinit bool g_has_zicntr = false;

inline void
riscv_enable_stie () noexcept
{
  __asm__ __volatile__ ("csrs sie, %0" ::"r"(RISCV_SIE_STIE) : "memory");
}

inline void
riscv_disable_stie () noexcept
{
  __asm__ __volatile__ ("csrc sie, %0" ::"r"(RISCV_SIE_STIE) : "memory");
}

inline void
riscv_write_stimecmp (uint64_t deadline) noexcept
{
  // CSR 0x14d is S-mode stimecmp (Sstc extension).
  __asm__ __volatile__ ("csrw 0x14d, %0" ::"r"(deadline) : "memory");
}

} // namespace

void
riscv_timer_init_early (uint64_t freq_hz, bool has_sstc,
                        bool has_zicntr) noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  g_has_sstc = has_sstc;
  g_has_zicntr = has_zicntr;

  riscv_disable_stie ();
  time_init_early (freq_hz, arch_raw_ticks ());
}

void
arch_timer_set_oneshot (int64_t raw_deadline) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  const uint64_t target
      = (raw_deadline > 0) ? static_cast<uint64_t> (raw_deadline) : 0;

  if (g_has_sstc)
    {
      riscv_write_stimecmp (target);
    }
  else
    {
      const lx_status_t st = sbi_set_timer (target);
      LX_DEBUG_ASSERT (st == LX_OK);
      (void)st;
    }

  riscv_enable_stie ();
}

void
arch_timer_stop () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  riscv_disable_stie ();
}

void
arch_timer_shutdown () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  riscv_disable_stie ();
}

bool
arch_usermode_can_read_ticks () noexcept
{
  return g_has_zicntr;
}

void
riscv_timer_irq_handler () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  // Mask STIE before servicing to prevent re-triggering on level-sensitive
  // timer interrupt before timer_tick_hard_irq () reprograms the comparator.
  riscv_disable_stie ();
  timer_tick_hard_irq ();
}
