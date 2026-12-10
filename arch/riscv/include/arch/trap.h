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
// RISC-V64 S-mode trap frame layout, assembly offsets, and trap/IPI hooks.

#ifndef ARCH_RISCV_TRAP_H
#define ARCH_RISCV_TRAP_H

// Byte offsets into struct arch_trap_frame (verified by static_assert in C++).
#define RISCV_TF_RA 0
#define RISCV_TF_SP 8
#define RISCV_TF_GP 16
#define RISCV_TF_TP 24
#define RISCV_TF_T0 32
#define RISCV_TF_T1 40
#define RISCV_TF_T2 48
#define RISCV_TF_S0 56
#define RISCV_TF_S1 64
#define RISCV_TF_A0 72
#define RISCV_TF_A1 80
#define RISCV_TF_A2 88
#define RISCV_TF_A3 96
#define RISCV_TF_A4 104
#define RISCV_TF_A5 112
#define RISCV_TF_A6 120
#define RISCV_TF_A7 128
#define RISCV_TF_S2 136
#define RISCV_TF_S3 144
#define RISCV_TF_S4 152
#define RISCV_TF_S5 160
#define RISCV_TF_S6 168
#define RISCV_TF_S7 176
#define RISCV_TF_S8 184
#define RISCV_TF_S9 192
#define RISCV_TF_S10 200
#define RISCV_TF_S11 208
#define RISCV_TF_T3 216
#define RISCV_TF_T4 224
#define RISCV_TF_T5 232
#define RISCV_TF_T6 240
#define RISCV_TF_SEPC 248
#define RISCV_TF_SSTATUS 256
#define RISCV_TF_STVAL 264
#define RISCV_TF_SCAUSE 272
#define RISCV_TF_SIZE 288

// Byte offsets into struct cpu_local (Zone 2, verified by static_assert).
#define RISCV_CPU_IRQ_DEPTH 64
#define RISCV_CPU_KERNEL_SP 88
#define RISCV_CPU_TRAP_SCRATCH 96
#define RISCV_CPU_IRQ_STACK_TOP 104

#define RISCV_SSTATUS_SPP_BIT 0x100

#ifndef __ASSEMBLER__

#include <stdint.h>

#include <lume/cpu_set.h>

struct alignas (16) arch_trap_frame
{
  uint64_t ra;
  uint64_t sp;
  uint64_t gp;
  uint64_t tp;
  uint64_t t0;
  uint64_t t1;
  uint64_t t2;
  uint64_t s0;
  uint64_t s1;
  uint64_t a0;
  uint64_t a1;
  uint64_t a2;
  uint64_t a3;
  uint64_t a4;
  uint64_t a5;
  uint64_t a6;
  uint64_t a7;
  uint64_t s2;
  uint64_t s3;
  uint64_t s4;
  uint64_t s5;
  uint64_t s6;
  uint64_t s7;
  uint64_t s8;
  uint64_t s9;
  uint64_t s10;
  uint64_t s11;
  uint64_t t3;
  uint64_t t4;
  uint64_t t5;
  uint64_t t6;
  uint64_t sepc;
  uint64_t sstatus;
  uint64_t stval;
  uint64_t scause;
  uint64_t reserved_pad;
};

static_assert (sizeof (arch_trap_frame) == RISCV_TF_SIZE);

extern "C" void riscv_trap_entry () noexcept;
extern "C" void riscv_trap_dispatch (arch_trap_frame *frame) noexcept;

// Installs riscv_trap_entry into stvec, zeroes sscratch, and unmasks SSIE/SEIE.
void riscv_trap_init_cpu () noexcept;

// Registers the platform external interrupt controller handler (e.g. PLIC/IMSIC).
void
riscv_register_external_irq_handler (void (*handler) () noexcept) noexcept;

// Read-only logical cpu_id -> physical hart_id mapping (avoids touching remote
// cpu_local Zone 2 during cross-CPU IPI delivery).
void riscv_register_hart_id (cpu_id_t cpu_id, uint64_t hart_id) noexcept;
[[nodiscard]] uint64_t riscv_cpu_to_hart_id (cpu_id_t cpu_id) noexcept;

#endif // !__ASSEMBLER__

#endif // ARCH_RISCV_TRAP_H
