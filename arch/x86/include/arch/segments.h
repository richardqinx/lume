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
// x86-64 GDT segment selectors, IST assignments, and 64-bit hardware TSS.

#ifndef ARCH_X86_SEGMENTS_H
#define ARCH_X86_SEGMENTS_H

#define X86_KERNEL_CS 0x08
#define X86_KERNEL_DS 0x10
#define X86_USER_DS 0x1b
#define X86_USER_CS 0x23
#define X86_TSS_SEL 0x28

// Byte offset of `irq_stack_top` inside `x86_cpu_tss_block` (immediately
// after the 104-byte hardware TSS pointed to by `cur_cpu ()->arch.tss`).
#define X86_TSS_IRQ_STACK_TOP 104

#ifndef __ASSEMBLER__

#include <stddef.h>
#include <stdint.h>

#include <lib/arch/x86/descriptor.h>
#include <lume/cpu_set.h>

inline constexpr uint8_t X86_IST_NONE = 0;
inline constexpr uint8_t X86_IST_DOUBLE_FAULT = 1;
inline constexpr uint8_t X86_IST_NMI = 2;
inline constexpr uint8_t X86_IST_MCE = 3;

// Reuses lib/arch's 104-byte Intel/AMD 64-bit TSS layout while completing the
// forward declaration `struct x86_tss;` in arch/x86/include/arch/cpu_state.h.
struct x86_tss : arch::task_state_segment64
{
};

static_assert (sizeof (x86_tss) == 104);

// Cache-line isolated per-CPU TSS block pairing the 104-byte hardware TSS
// with the top of the per-CPU independent IRQ stack so idt_entry.S can fetch
// `irq_stack_top` via `cur_cpu ()->arch.tss` without enlarging `cpu_local`.
struct alignas (CACHE_LINE_SIZE) x86_cpu_tss_block
{
  x86_tss tss{};
  uintptr_t irq_stack_top = 0;
};

static_assert (offsetof (x86_cpu_tss_block, tss) == 0);
static_assert (offsetof (x86_cpu_tss_block, irq_stack_top)
               == X86_TSS_IRQ_STACK_TOP);

// Initializes and loads the per-CPU GDT and 64-bit TSS (binding IST stacks
// for #DF, #NMI, and #MC, plus an optional 16-byte aligned independent IRQ
// stack top) and stores the TSS pointer in cur_cpu ()->arch.tss.
void x86_gdt_tss_init_cpu (cpu_id_t cpu_id, uintptr_t rsp0, uintptr_t ist_df,
                           uintptr_t ist_nmi, uintptr_t ist_mce,
                           uintptr_t irq_stack_top = 0) noexcept;

// Updates the per-CPU independent IRQ stack top (must be 16-byte aligned, or
// 0 to disable IRQ stack switching during early bringup).
void x86_set_irq_stack_top (cpu_id_t cpu_id, uintptr_t irq_stack_top) noexcept;

#endif // !__ASSEMBLER__

#endif // ARCH_X86_SEGMENTS_H
