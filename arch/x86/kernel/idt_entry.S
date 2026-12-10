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
// x86-64 256-vector IDT assembly entry stubs and common trap frame save/exit.

#include <arch/segments.h>
#include <arch/trap.h>
#include <lib/arch/asm.h>

.macro x86_isr_stub_define name
  .pushsection .text.isr.stubs, "ax", %progbits
  .ifeq isr_vec
    .balign 64
  .endif
  .function \name, local, nosection=nosection
    isr_has_err = (isr_vec == 8) || (isr_vec >= 10 && isr_vec <= 14) || (isr_vec == 17) || (isr_vec == 21)
    .if !isr_has_err
      pushq $0
    .endif
    pushq $isr_vec
    jmp x86_trap_common
  .end_function
  .popsection
  .quad \name
.endm

.macro x86_isr_stub_next
  x86_isr_stub_define x86_isr_stub_\@
  isr_vec = isr_vec + 1
.endm

.pushsection .rodata.isr_table, "a", %progbits
.balign 8
.global X86_ISR_TABLE
.type X86_ISR_TABLE, %object
X86_ISR_TABLE:
  isr_vec = 0
  .rept 256
    x86_isr_stub_next
  .endr
.size X86_ISR_TABLE, . - X86_ISR_TABLE
.popsection

.section .text.trap, "ax", %progbits
.balign 64

.function x86_trap_common, global
  cld

  // Save all general-purpose registers matching struct arch_trap_frame.
  pushq %rax
  pushq %rbx
  pushq %rcx
  pushq %rdx
  pushq %rsi
  pushq %rdi
  pushq %rbp
  pushq %r8
  pushq %r9
  pushq %r10
  pushq %r11
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15

  // Switch GS base to kernel cpu_local if interrupted from ring 3 (CPL != 0).
  testb $3, X86_TF_CS(%rsp)
  jz .Lx86_from_kernel
  swapgs

.Lx86_from_kernel:
  // Keep arch_trap_frame * in callee-saved %rbx and pass it in %rdi.
  movq %rsp, %rbx
  movq %rsp, %rdi

  // Switch to the per-CPU independent IRQ stack for outermost asynchronous
  // interrupts (vectors 32..254) when irq_depth == 0 and a stack is configured.
  // Exceptions (< 32) stay on the thread/IST stack without touching %gs.
  cmpq $32, X86_TF_VECTOR(%rbx)
  jb .Lx86_use_current_stack
  cmpq $255, X86_TF_VECTOR(%rbx)
  je .Lx86_use_current_stack
  cmpl $0, %gs:X86_CPU_IRQ_DEPTH
  jne .Lx86_use_current_stack
  movq %gs:X86_CPU_TSS, %rax
  testq %rax, %rax
  jz .Lx86_use_current_stack
  movq X86_TSS_IRQ_STACK_TOP(%rax), %rcx
  testq %rcx, %rcx
  jz .Lx86_use_current_stack
  movq %rcx, %rsp

.Lx86_use_current_stack:
  // Align stack to 16 bytes for System V ABI before entering C++.
  andq $-16, %rsp
  call x86_trap_dispatch
  movq %rbx, %rsp

  // Restore user GS base if returning to ring 3.
  testb $3, X86_TF_CS(%rsp)
  jz .Lx86_to_kernel
  swapgs

.Lx86_to_kernel:
  popq %r15
  popq %r14
  popq %r13
  popq %r12
  popq %r11
  popq %r10
  popq %r9
  popq %r8
  popq %rbp
  popq %rdi
  popq %rsi
  popq %rdx
  popq %rcx
  popq %rbx
  popq %rax

  // Drop synthetic/pushed vector and error_code, then iretq.
  addq $16, %rsp
  iretq
.end_function
