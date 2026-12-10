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

#ifndef __ASSEMBLER__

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

// Initializes and loads the per-CPU GDT and 64-bit TSS (binding IST stacks
// for #DF, #NMI, and #MC) and stores the TSS pointer in cur_cpu ()->arch.tss.
void x86_gdt_tss_init_cpu (cpu_id_t cpu_id, uintptr_t rsp0, uintptr_t ist_df,
                           uintptr_t ist_nmi, uintptr_t ist_mce) noexcept;

#endif // !__ASSEMBLER__

#endif // ARCH_X86_SEGMENTS_H
