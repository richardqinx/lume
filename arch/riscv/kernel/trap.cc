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
// RISC-V64 S-mode trap/interrupt/exception dispatcher.

#include <arch/trap.h>

#include <stddef.h>

#include <ktl/atomic.h>
#include <lib/arch/riscv64/system.h>
#include <lume/arch_cpu.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/ipi.h>
#include <lume/irq.h>
#include <lume/klog.h>

// Verify assembly offset constants match C++ struct layouts exactly.
static_assert (offsetof (arch_trap_frame, ra) == RISCV_TF_RA);
static_assert (offsetof (arch_trap_frame, sp) == RISCV_TF_SP);
static_assert (offsetof (arch_trap_frame, tp) == RISCV_TF_TP);
static_assert (offsetof (arch_trap_frame, t0) == RISCV_TF_T0);
static_assert (offsetof (arch_trap_frame, s0) == RISCV_TF_S0);
static_assert (offsetof (arch_trap_frame, a0) == RISCV_TF_A0);
static_assert (offsetof (arch_trap_frame, s11) == RISCV_TF_S11);
static_assert (offsetof (arch_trap_frame, t6) == RISCV_TF_T6);
static_assert (offsetof (arch_trap_frame, sepc) == RISCV_TF_SEPC);
static_assert (offsetof (arch_trap_frame, sstatus) == RISCV_TF_SSTATUS);
static_assert (offsetof (arch_trap_frame, stval) == RISCV_TF_STVAL);
static_assert (offsetof (arch_trap_frame, scause) == RISCV_TF_SCAUSE);

static_assert (offsetof (cpu_local, irq_depth) == RISCV_CPU_IRQ_DEPTH);
static_assert (offsetof (cpu_local, arch)
                   + offsetof (arch_cpu_state, kernel_sp)
               == RISCV_CPU_KERNEL_SP);
static_assert (offsetof (cpu_local, arch)
                   + offsetof (arch_cpu_state, trap_scratch)
               == RISCV_CPU_TRAP_SCRATCH);
static_assert (offsetof (cpu_local, arch)
                   + offsetof (arch_cpu_state, irq_stack_top)
               == RISCV_CPU_IRQ_STACK_TOP);

namespace
{

constexpr uintptr_t RISCV_SIE_SSIE = uintptr_t{ 1 } << 1;
constexpr uintptr_t RISCV_SIE_SEIE = uintptr_t{ 1 } << 9;
constexpr uintptr_t RISCV_SIP_SSIP = uintptr_t{ 1 } << 1;

constinit ktl::atomic<void (*) () noexcept> g_external_irq_handler{ nullptr };

[[noreturn]] void
fatal_trap (const arch_trap_frame *frame, const char *reason) noexcept
{
  KLOG_ERR ("riscv64 fatal trap (%s): scause=0x%lx sepc=0x%lx stval=0x%lx "
            "sstatus=0x%lx ra=0x%lx sp=0x%lx",
            reason, static_cast<unsigned long> (frame->scause),
            static_cast<unsigned long> (frame->sepc),
            static_cast<unsigned long> (frame->stval),
            static_cast<unsigned long> (frame->sstatus),
            static_cast<unsigned long> (frame->ra),
            static_cast<unsigned long> (frame->sp));
  LX_PANIC ("unhandled riscv64 trap: %s (scause=0x%lx sepc=0x%lx)", reason,
            static_cast<unsigned long> (frame->scause),
            static_cast<unsigned long> (frame->sepc));
}

} // namespace

void
riscv_register_external_irq_handler (void (*handler) () noexcept) noexcept
{
  g_external_irq_handler.store (handler, ktl::memory_order_release);
}

void
riscv_trap_init_cpu () noexcept
{
  LX_ASSERT (arch_irqs_disabled ());

  // Zero sscratch while executing in S-mode.
  __asm__ __volatile__ ("csrw sscratch, zero" ::: "memory");

  // Install direct-mode S-mode trap entry vector via lib/arch sysreg wrapper.
  const uintptr_t entry = reinterpret_cast<uintptr_t> (&riscv_trap_entry);
  LX_ASSERT ((entry & 0x3u) == 0);
  arch::riscv_stvec::get ()
      .from_value (0)
      .set_base (entry)
      .set_mode (arch::riscv_stvec::mode_type::DIRECT)
      .write ();

  // Unmask software (IPI) and external (PLIC/AIA) interrupts in sie;
  // timer interrupt (STIE) is managed on-demand by arch_timer_set_oneshot ().
  const uintptr_t mask = RISCV_SIE_SSIE | RISCV_SIE_SEIE;
  __asm__ __volatile__ ("csrs sie, %0" ::"r"(mask) : "memory");
}

extern "C" void
riscv_trap_dispatch (arch_trap_frame *frame) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (frame != nullptr);

  arch::riscv_scause cause;
  cause.set_reg_value (frame->scause);

  arch::riscv_sstatus sstatus;
  sstatus.set_reg_value (frame->sstatus);

  const bool from_user = !sstatus.spp ();
  const bool prev_irqs_enabled = sstatus.spie ();

  if (cause.interrupt ())
    {
      irq_enter ();
      switch (static_cast<arch::riscv_scause::interrupt_exception> (
          cause.exception_code ()))
        {
        case arch::riscv_scause::SOFTWARE_INTERRUPT:
          // Clear SSIP BEFORE draining ipi_pending so a concurrent sender
          // setting a new bit and raising SSIP is never lost.
          __asm__ __volatile__ ("csrc sip, %0" ::"r"(RISCV_SIP_SSIP)
                                : "memory");
          ipi_handle_local ();
          break;

        case arch::riscv_scause::TIMER_INTERRUPT:
          riscv_timer_irq_handler ();
          break;

        case arch::riscv_scause::EXTERNAL_INTERRUPT:
          {
            auto handler
                = g_external_irq_handler.load (ktl::memory_order_acquire);
            if (handler != nullptr)
              {
                handler ();
              }
            break;
          }

        default:
          fatal_trap (frame, "unknown async interrupt");
        }
      irq_exit (prev_irqs_enabled);
      return;
    }

  // Synchronous exception path.
  const auto exc
      = static_cast<arch::riscv_scause::exception> (cause.exception_code ());

  if (exc == arch::riscv_scause::ECALL_UMODE)
    {
      LX_ASSERT (from_user);
      frame->sepc += 4;
      arch_syscall_dispatch (frame);
      return;
    }

  if (exc == arch::riscv_scause::INSTRUCTION_PAGE_FAULT
      || exc == arch::riscv_scause::LOAD_PAGE_FAULT
      || exc == arch::riscv_scause::STORE_PAGE_FAULT)
    {
      vm_pf_flags pf_flags = vm_pf_flags::NONE;
      if (exc == arch::riscv_scause::INSTRUCTION_PAGE_FAULT)
        {
          pf_flags = vm_pf_flags::EXEC;
        }
      else if (exc == arch::riscv_scause::STORE_PAGE_FAULT)
        {
          pf_flags = vm_pf_flags::WRITE;
        }
      else
        {
          pf_flags = vm_pf_flags::READ;
        }

      if (vm_handle_page_fault (frame->stval, pf_flags, from_user, frame)
          == LX_OK)
        {
          return;
        }

      if (!from_user)
        {
          const auto fixup = arch_kernel_fixup_lookup (frame->sepc);
          if (fixup.has_value ())
            {
              frame->sepc = *fixup;
              return;
            }
          fatal_trap (frame, cause.description ());
        }
    }

  if (from_user)
    {
      if (arch_user_exception_dispatch (
              static_cast<uint32_t> (cause.exception_code ()), frame->stval,
              frame)
          == LX_OK)
        {
          return;
        }
    }

  fatal_trap (frame, cause.description ());
}
