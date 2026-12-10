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
// x86-64 trap frame layout, IDT vector map, and trap/IDT initialization API.

#ifndef ARCH_X86_TRAP_H
#define ARCH_X86_TRAP_H

// Byte offsets into struct arch_trap_frame (verified by static_assert in C++).
#define X86_TF_R15 0
#define X86_TF_R14 8
#define X86_TF_R13 16
#define X86_TF_R12 24
#define X86_TF_R11 32
#define X86_TF_R10 40
#define X86_TF_R9 48
#define X86_TF_R8 56
#define X86_TF_RBP 64
#define X86_TF_RDI 72
#define X86_TF_RSI 80
#define X86_TF_RDX 88
#define X86_TF_RCX 96
#define X86_TF_RBX 104
#define X86_TF_RAX 112
#define X86_TF_VECTOR 120
#define X86_TF_ERROR_CODE 128
#define X86_TF_RIP 136
#define X86_TF_CS 144
#define X86_TF_RFLAGS 152
#define X86_TF_RSP 160
#define X86_TF_SS 168
#define X86_TF_SIZE 176

// Byte offsets into `struct cpu_local` used by `idt_entry.S` for per-CPU IRQ
// stack switching (verified by static_assert in arch/x86/kernel/trap.cc).
#define X86_CPU_IRQ_DEPTH 64
#define X86_CPU_TSS 120

#ifndef __ASSEMBLER__

#include <stdint.h>

#include <lume/result.h>
#include <lume/status.h>

// Fixed x86-64 IDT vector allocation.
inline constexpr uint8_t X86_VEC_EXTERNAL_BASE = 32;
inline constexpr uint8_t X86_VEC_EXTERNAL_MAX = 239;
inline constexpr uint8_t X86_VEC_LAPIC_TIMER = 240;
inline constexpr uint8_t X86_VEC_IPI_RESCHED = 241;
inline constexpr uint8_t X86_VEC_IPI_TLB = 242;
inline constexpr uint8_t X86_VEC_IPI_SYNC_ICACHE = 243;
inline constexpr uint8_t X86_VEC_IPI_HALT = 244;
inline constexpr uint8_t X86_VEC_LAPIC_ERROR = 254;
inline constexpr uint8_t X86_VEC_LAPIC_SPURIOUS = 255;

struct arch_trap_frame
{
  uint64_t r15;
  uint64_t r14;
  uint64_t r13;
  uint64_t r12;
  uint64_t r11;
  uint64_t r10;
  uint64_t r9;
  uint64_t r8;
  uint64_t rbp;
  uint64_t rdi;
  uint64_t rsi;
  uint64_t rdx;
  uint64_t rcx;
  uint64_t rbx;
  uint64_t rax;
  uint64_t vector;
  uint64_t error_code;
  uint64_t rip;
  uint64_t cs;
  uint64_t rflags;
  uint64_t rsp;
  uint64_t ss;
};

static_assert (sizeof (arch_trap_frame) == X86_TF_SIZE);

extern "C" void x86_trap_dispatch (arch_trap_frame *frame) noexcept;

// Populates the shared 256-entry 64-bit IDT (binding IST stacks for #DF, #NMI,
// and #MC) and loads IDTR on each CPU.
void x86_idt_init () noexcept;
void x86_idt_load_cpu () noexcept;

// Allocates or releases an external IDT vector (or a contiguous naturally
// aligned power-of-two block of up to 32 vectors for PCI MSI/MSI-X) in
// [32..239], mapped to `[base_global_irq .. base_global_irq + count - 1]`.
[[nodiscard]] lx::result<uint8_t>
x86_alloc_external_vector (uint32_t global_irq) noexcept;
void x86_free_external_vector (uint8_t vec) noexcept;

[[nodiscard]] lx::result<uint8_t>
x86_alloc_external_vector_block (uint32_t base_global_irq,
                                 uint32_t count) noexcept;
void x86_free_external_vector_block (uint8_t base_vec,
                                     uint32_t count) noexcept;

// Lock-free NMI handler chain (safe to dispatch from NMI IST context without
// taking any spinlock). Return true if the handler claimed/handled the NMI.
inline constexpr uint32_t MAX_X86_NMI_HANDLERS = 4;
using x86_nmi_handler_t = bool (*) (arch_trap_frame *frame) noexcept;

[[nodiscard]] lx_status_t
x86_register_nmi_handler (x86_nmi_handler_t handler) noexcept;
[[nodiscard]] lx_status_t
x86_unregister_nmi_handler (x86_nmi_handler_t handler) noexcept;

#endif // !__ASSEMBLER__

#endif // ARCH_X86_TRAP_H
