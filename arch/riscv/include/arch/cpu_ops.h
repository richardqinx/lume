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
// RISC-V 64-bit inline Per-CPU and local interrupt primitives.

#ifndef ARCH_RISCV_CPU_OPS_H
#define ARCH_RISCV_CPU_OPS_H

#include <stddef.h>
#include <stdint.h>

#include <lib/arch/intrin.h>

inline constexpr uintptr_t RISCV_SSTATUS_SIE = uintptr_t{ 1 } << 1;

[[nodiscard]] inline arch_irq_state_t
arch_irq_save () noexcept
{
  arch_irq_state_t prev = 0;
  __asm__ __volatile__ ("csrrci %0, sstatus, 2" : "=r"(prev) : : "memory");
  return prev;
}

inline void
arch_irq_restore (arch_irq_state_t state) noexcept
{
  if ((state & RISCV_SSTATUS_SIE) != 0)
    {
      __asm__ __volatile__ ("csrsi sstatus, 2" : : : "memory");
    }
  else
    {
      __asm__ __volatile__ ("csrci sstatus, 2" : : : "memory");
    }
}

[[nodiscard]] inline bool
arch_irqs_disabled () noexcept
{
  uintptr_t sstatus = 0;
  __asm__ __volatile__ ("csrr %0, sstatus" : "=r"(sstatus));
  return (sstatus & RISCV_SSTATUS_SIE) == 0;
}

inline void
arch_set_cur_cpu (cpu_local *cpu) noexcept
{
  __asm__ __volatile__ ("mv tp, %0" : : "r"(cpu) : "memory");
}

[[nodiscard]] inline cpu_local *
arch_cur_cpu () noexcept
{
  cpu_local *cpu = nullptr;
  __asm__ __volatile__ ("mv %0, tp" : "=r"(cpu));
  return cpu;
}

[[nodiscard]] inline uint32_t
arch_cur_irq_depth () noexcept
{
  uint32_t depth = 0;
  __asm__ __volatile__ ("lwu %0, %1(tp)"
                        : "=r"(depth)
                        : "i"(offsetof (cpu_local, irq_depth)));
  return depth;
}

[[nodiscard]] inline cpu_id_t
arch_cur_cpu_id_raw () noexcept
{
  cpu_id_t id = CPU_ID_INVALID;
  __asm__ __volatile__ ("lwu %0, %1(tp)"
                        : "=r"(id)
                        : "i"(offsetof (cpu_local, cpu_id)));
  return id;
}

[[nodiscard]] inline task_struct *
arch_cur_task () noexcept
{
  task_struct *task = nullptr;
  __asm__ __volatile__ ("ld %0, %1(tp)"
                        : "=r"(task)
                        : "i"(offsetof (cpu_local, current_task)));
  return task;
}

inline void
arch_pause () noexcept
{
  arch::yield ();
}

inline void
arch_flush_tlb_all () noexcept
{
  // Explicit x0, x0 operands invalidate all ASIDs and global mappings.
  __asm__ __volatile__ ("sfence.vma x0, x0" : : : "memory");
}

inline void
arch_sync_icache_local () noexcept
{
  __asm__ __volatile__ ("fence.i" : : : "memory");
}

#endif // ARCH_RISCV_CPU_OPS_H
