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
// x86-64 inline Per-CPU (%gs-based) and local interrupt primitives.

#ifndef ARCH_X86_CPU_OPS_H
#define ARCH_X86_CPU_OPS_H

#include <stddef.h>
#include <stdint.h>

#include <lib/arch/intrin.h>

inline constexpr uintptr_t X86_RFLAGS_IF = uintptr_t{ 1 } << 9;
inline constexpr uint32_t X86_MSR_IA32_GS_BASE = 0xc0000101u;

[[nodiscard]] inline arch_irq_state_t
arch_irq_save () noexcept
{
  arch_irq_state_t flags = 0;
  __asm__ __volatile__ ("pushfq\n\tpopq %0\n\tcli"
                        : "=rm"(flags)
                        :
                        : "memory", "cc");
  return flags;
}

inline void
arch_irq_restore (arch_irq_state_t state) noexcept
{
  __asm__ __volatile__ ("pushq %0\n\tpopfq" : : "rm"(state) : "memory", "cc");
}

[[nodiscard]] inline bool
arch_irqs_disabled () noexcept
{
  arch_irq_state_t flags = 0;
  __asm__ __volatile__ ("pushfq\n\tpopq %0" : "=rm"(flags));
  return (flags & X86_RFLAGS_IF) == 0;
}

inline void
arch_set_cur_cpu (cpu_local *cpu) noexcept
{
  cpu->arch.self = cpu;
  const uint64_t addr = reinterpret_cast<uintptr_t> (cpu);
  const uint32_t lo = static_cast<uint32_t> (addr);
  const uint32_t hi = static_cast<uint32_t> (addr >> 32);
  __asm__ __volatile__ ("wrmsr"
                        :
                        : "c"(X86_MSR_IA32_GS_BASE), "a"(lo), "d"(hi)
                        : "memory");
}

[[nodiscard]] inline cpu_local *
arch_cur_cpu () noexcept
{
  cpu_local *cpu = nullptr;
  constexpr size_t self_offset
      = offsetof (cpu_local, arch) + offsetof (arch_cpu_state, self);
  __asm__ __volatile__ ("movq %%gs:%c1, %0" : "=r"(cpu) : "i"(self_offset));
  return cpu;
}

[[nodiscard]] inline uint32_t
arch_cur_irq_depth () noexcept
{
  uint32_t depth = 0;
  __asm__ __volatile__ ("movl %%gs:%c1, %0"
                        : "=r"(depth)
                        : "i"(offsetof (cpu_local, irq_depth)));
  return depth;
}

[[nodiscard]] inline cpu_id_t
arch_cur_cpu_id_raw () noexcept
{
  cpu_id_t id = CPU_ID_INVALID;
  __asm__ __volatile__ ("movl %%gs:%c1, %0"
                        : "=r"(id)
                        : "i"(offsetof (cpu_local, cpu_id)));
  return id;
}

[[nodiscard]] inline task_struct *
arch_cur_task () noexcept
{
  task_struct *task = nullptr;
  __asm__ __volatile__ ("movq %%gs:%c1, %0"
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
arch_sync_icache_local () noexcept
{
  // x86-64 maintains coherent instruction and data caches.
}

#endif // ARCH_X86_CPU_OPS_H
