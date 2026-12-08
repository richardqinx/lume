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
// Machine-dependent (MD) CPU primitive contract for Lume Layer 1 Per-CPU.

#ifndef LUME_ARCH_CPU_H
#define LUME_ARCH_CPU_H

#include <stdint.h>

#include <arch/cpu_state.h>
#include <lume/cpu_set.h>

struct cpu_local;
struct task_struct;
struct vm_page;

using arch_irq_state_t = uintptr_t;

enum class ipi_reason : uint8_t
{
  RESCHEDULE = 0,
  TLB_SHOOTDOWN = 1,
  SYNC_ICACHE = 2,
  HALT = 3,
};

// Local interrupt mask control.
[[nodiscard]] arch_irq_state_t arch_irq_save () noexcept;
void arch_irq_restore (arch_irq_state_t state) noexcept;
[[nodiscard]] bool arch_irqs_disabled () noexcept;

// Per-CPU base pointer bind / read.
void arch_set_cur_cpu (cpu_local *cpu) noexcept;
[[nodiscard]] cpu_local *arch_cur_cpu () noexcept;

// Single-instruction / TLS local reads safe even in preemptible THREAD mode.
[[nodiscard]] uint32_t arch_cur_irq_depth () noexcept;
[[nodiscard]] cpu_id_t arch_cur_cpu_id_raw () noexcept;
[[nodiscard]] task_struct *arch_cur_task () noexcept;

// Spin-wait hint, full local TLB invalidation (all ASIDs/PCIDs + global),
// instruction-cache sync, cross-CPU IPI, context switch (returning the actual
// outgoing task on resume), and permanent offline halt.
void arch_pause () noexcept;
void arch_flush_tlb_all () noexcept;
void arch_sync_icache_local () noexcept;
void arch_sync_icache_page (vm_page *pg) noexcept;
void arch_send_ipi (const cpu_set &targets, ipi_reason reason) noexcept;
[[nodiscard]] task_struct *arch_context_switch (task_struct *prev,
                                                task_struct *next) noexcept;
[[noreturn]] void arch_cpu_halt_offline () noexcept;

#endif // LUME_ARCH_CPU_H
