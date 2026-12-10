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
// RISC-V64 S-mode trap entry/exit with per-CPU IRQ stack switching.
//
// Invariant:
// - In S-mode: tp holds cur_cpu (), sscratch == 0.
// - In U-mode: sscratch holds cur_cpu (), tp holds user thread pointer.

#include <arch/trap.h>
#include <lib/arch/asm.h>

.section .text.trap, "ax", %progbits
.balign 4

.function riscv_trap_entry, global
  // Distinguish U-mode vs S-mode in one instruction without clobbering GPRs.
  csrrw tp, sscratch, tp
  bnez tp, .Ltrap_from_user

  // Came from S-mode: recover tp == cur_cpu () and keep sscratch == 0.
  csrrw tp, sscratch, zero
  sd sp, RISCV_CPU_TRAP_SCRATCH(tp)
  addi sp, sp, -RISCV_TF_SIZE
  sd t0, RISCV_TF_T0(sp)
  sd tp, RISCV_TF_TP(sp)
  j .Ltrap_save_common

.Ltrap_from_user:
  // Came from U-mode: tp == cur_cpu (), sscratch == user_tp, sp == user_sp.
  sd sp, RISCV_CPU_TRAP_SCRATCH(tp)
  ld sp, RISCV_CPU_KERNEL_SP(tp)
  addi sp, sp, -RISCV_TF_SIZE
  sd t0, RISCV_TF_T0(sp)
  csrrw t0, sscratch, zero
  sd t0, RISCV_TF_TP(sp)

.Ltrap_save_common:
  // Save original pre-trap sp captured in trap_scratch.
  ld t0, RISCV_CPU_TRAP_SCRATCH(tp)
  sd t0, RISCV_TF_SP(sp)

  sd ra, RISCV_TF_RA(sp)
  sd gp, RISCV_TF_GP(sp)
  sd t1, RISCV_TF_T1(sp)
  sd t2, RISCV_TF_T2(sp)
  sd s0, RISCV_TF_S0(sp)
  sd s1, RISCV_TF_S1(sp)
  sd a0, RISCV_TF_A0(sp)
  sd a1, RISCV_TF_A1(sp)
  sd a2, RISCV_TF_A2(sp)
  sd a3, RISCV_TF_A3(sp)
  sd a4, RISCV_TF_A4(sp)
  sd a5, RISCV_TF_A5(sp)
  sd a6, RISCV_TF_A6(sp)
  sd a7, RISCV_TF_A7(sp)
  sd s2, RISCV_TF_S2(sp)
  sd s3, RISCV_TF_S3(sp)
  sd s4, RISCV_TF_S4(sp)
  sd s5, RISCV_TF_S5(sp)
  sd s6, RISCV_TF_S6(sp)
  sd s7, RISCV_TF_S7(sp)
  sd s8, RISCV_TF_S8(sp)
  sd s9, RISCV_TF_S9(sp)
  sd s10, RISCV_TF_S10(sp)
  sd s11, RISCV_TF_S11(sp)
  sd t3, RISCV_TF_T3(sp)
  sd t4, RISCV_TF_T4(sp)
  sd t5, RISCV_TF_T5(sp)
  sd t6, RISCV_TF_T6(sp)

  csrr t0, sepc
  csrr t1, sstatus
  csrr t2, stval
  csrr t3, scause
  sd t0, RISCV_TF_SEPC(sp)
  sd t1, RISCV_TF_SSTATUS(sp)
  sd t2, RISCV_TF_STVAL(sp)
  sd t3, RISCV_TF_SCAUSE(sp)

  // Save arch_trap_frame * in callee-saved s0 across C++ call.
  mv s0, sp
  mv a0, sp

  // Switch to per-CPU dedicated IRQ stack on outermost asynchronous interrupt
  // (scause < 0 && irq_depth == 0 && irq_stack_top != 0).
  bgez t3, .Ltrap_call_dispatch
  lwu t1, RISCV_CPU_IRQ_DEPTH(tp)
  bnez t1, .Ltrap_call_dispatch
  ld t2, RISCV_CPU_IRQ_STACK_TOP(tp)
  beqz t2, .Ltrap_call_dispatch
  mv sp, t2

.Ltrap_call_dispatch:
  call riscv_trap_dispatch
  mv sp, s0

  // Restore CSRs (forcing SIE == 0 until sret atomically restores SPIE) and
  // check whether returning to U-mode (SPP == 0) vs S-mode (SPP != 0).
  ld t0, RISCV_TF_SEPC(sp)
  ld t1, RISCV_TF_SSTATUS(sp)
  andi t2, t1, ~2
  csrw sepc, t0
  csrw sstatus, t2

  andi t2, t1, RISCV_SSTATUS_SPP_BIT
  bnez t2, .Ltrap_restore_kernel

  // Returning to U-mode: save kernel stack top, arm sscratch = cur_cpu (),
  // and restore user tp from frame.
  addi t0, sp, RISCV_TF_SIZE
  sd t0, RISCV_CPU_KERNEL_SP(tp)
  csrw sscratch, tp
  ld tp, RISCV_TF_TP(sp)

.Ltrap_restore_kernel:
  // Note: when returning to S-mode we intentionally DO NOT reload tp from
  // RISCV_TF_TP(sp): the task may have migrated to another CPU inside
  // sched_preempt_from_irq (), so tp MUST stay pointing to the current CPU!
  ld ra, RISCV_TF_RA(sp)
  ld gp, RISCV_TF_GP(sp)
  ld t0, RISCV_TF_T0(sp)
  ld t1, RISCV_TF_T1(sp)
  ld t2, RISCV_TF_T2(sp)
  ld s0, RISCV_TF_S0(sp)
  ld s1, RISCV_TF_S1(sp)
  ld a0, RISCV_TF_A0(sp)
  ld a1, RISCV_TF_A1(sp)
  ld a2, RISCV_TF_A2(sp)
  ld a3, RISCV_TF_A3(sp)
  ld a4, RISCV_TF_A4(sp)
  ld a5, RISCV_TF_A5(sp)
  ld a6, RISCV_TF_A6(sp)
  ld a7, RISCV_TF_A7(sp)
  ld s2, RISCV_TF_S2(sp)
  ld s3, RISCV_TF_S3(sp)
  ld s4, RISCV_TF_S4(sp)
  ld s5, RISCV_TF_S5(sp)
  ld s6, RISCV_TF_S6(sp)
  ld s7, RISCV_TF_S7(sp)
  ld s8, RISCV_TF_S8(sp)
  ld s9, RISCV_TF_S9(sp)
  ld s10, RISCV_TF_S10(sp)
  ld s11, RISCV_TF_S11(sp)
  ld t3, RISCV_TF_T3(sp)
  ld t4, RISCV_TF_T4(sp)
  ld t5, RISCV_TF_T5(sp)
  ld t6, RISCV_TF_T6(sp)
  ld sp, RISCV_TF_SP(sp)
  sret
.end_function
