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
// x86-64 exception, LAPIC/IPI, and external interrupt dispatcher.

#include <arch/apic.h>
#include <arch/trap.h>

#include <stddef.h>

#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lib/arch/x86/interrupt.h>
#include <lib/arch/x86/system.h>
#include <lume/arch_cpu.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>
#include <lume/ipi.h>
#include <lume/irq.h>
#include <lume/klog.h>
#include <lume/spin_lock.h>

// Verify assembly offset constants match C++ struct layout exactly.
static_assert (offsetof (arch_trap_frame, r15) == X86_TF_R15);
static_assert (offsetof (arch_trap_frame, rax) == X86_TF_RAX);
static_assert (offsetof (arch_trap_frame, vector) == X86_TF_VECTOR);
static_assert (offsetof (arch_trap_frame, error_code) == X86_TF_ERROR_CODE);
static_assert (offsetof (arch_trap_frame, rip) == X86_TF_RIP);
static_assert (offsetof (arch_trap_frame, cs) == X86_TF_CS);
static_assert (offsetof (arch_trap_frame, rflags) == X86_TF_RFLAGS);
static_assert (offsetof (arch_trap_frame, rsp) == X86_TF_RSP);
static_assert (offsetof (arch_trap_frame, ss) == X86_TF_SS);

namespace
{

constexpr uint32_t VEC_UNBOUND = 0;
constexpr uint64_t X86_PF_ERR_PRESENT = uint64_t{ 1 } << 0;
constexpr uint64_t X86_PF_ERR_WRITE = uint64_t{ 1 } << 1;
constexpr uint64_t X86_PF_ERR_INSTR = uint64_t{ 1 } << 4;

constinit irq_spin_lock g_vec_alloc_lock{};
// Stores (global_irq + 1), or 0 (VEC_UNBOUND) so zero-initialized .bss is safe.
constinit ktl::array<ktl::atomic<uint32_t>, 256> g_vec_to_irq_plus1{};
constinit ktl::array<bool, 256> g_vec_used{};

[[noreturn]] void
fatal_exception (const arch_trap_frame *frame, uint64_t cr2) noexcept
{
  const auto vec = static_cast<arch::x86_interrupt> (frame->vector);
  const char *name = arch::x86_interrupt_name (vec);
  KLOG_ERR ("x86_64 fatal exception %s (vec=%lu err=0x%lx): rip=0x%lx "
            "cs=0x%lx rflags=0x%lx rsp=0x%lx cr2=0x%lx",
            name != nullptr ? name : "unknown",
            static_cast<unsigned long> (frame->vector),
            static_cast<unsigned long> (frame->error_code),
            static_cast<unsigned long> (frame->rip),
            static_cast<unsigned long> (frame->cs),
            static_cast<unsigned long> (frame->rflags),
            static_cast<unsigned long> (frame->rsp),
            static_cast<unsigned long> (cr2));
  LX_PANIC ("unhandled x86_64 exception vec=%lu rip=0x%lx err=0x%lx",
            static_cast<unsigned long> (frame->vector),
            static_cast<unsigned long> (frame->rip),
            static_cast<unsigned long> (frame->error_code));
}

} // namespace

lx::result<uint8_t>
x86_alloc_external_vector (uint32_t global_irq) noexcept
{
  if (global_irq >= MAX_IRQS)
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  irq_spin_lock_guard guard (&g_vec_alloc_lock);
  for (uint32_t v = X86_VEC_EXTERNAL_BASE; v <= X86_VEC_EXTERNAL_MAX; ++v)
    {
      if (!g_vec_used[v])
        {
          g_vec_used[v] = true;
          g_vec_to_irq_plus1[v].store (global_irq + 1u,
                                       ktl::memory_order_release);
          return lx::ok (static_cast<uint8_t> (v));
        }
    }
  return lx::error (LX_ERR_NO_RESOURCES);
}

void
x86_free_external_vector (uint8_t vec) noexcept
{
  if (vec < X86_VEC_EXTERNAL_BASE || vec > X86_VEC_EXTERNAL_MAX)
    {
      return;
    }
  irq_spin_lock_guard guard (&g_vec_alloc_lock);
  g_vec_to_irq_plus1[vec].store (VEC_UNBOUND, ktl::memory_order_release);
  g_vec_used[vec] = false;
}

extern "C" void
x86_trap_dispatch (arch_trap_frame *frame) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (frame != nullptr);

  const uint64_t vec = frame->vector;
  const bool from_user = (frame->cs & 3u) != 0;
  const bool prev_irqs_enabled = (frame->rflags & X86_RFLAGS_IF) != 0;

  // CPU exceptions (vectors 0..31).
  if (vec < X86_VEC_EXTERNAL_BASE)
    {
      const auto exc = static_cast<arch::x86_interrupt> (vec);
      if (exc == arch::x86_interrupt::PAGE_FAULT)
        {
          const uint64_t cr2 = arch::x86_cr2::read ().address ();
          vm_pf_flags pf_flags = vm_pf_flags::NONE;
          if ((frame->error_code & X86_PF_ERR_PRESENT) != 0)
            {
              pf_flags |= vm_pf_flags::PRESENT;
            }
          if ((frame->error_code & X86_PF_ERR_INSTR) != 0)
            {
              pf_flags |= vm_pf_flags::EXEC;
            }
          else if ((frame->error_code & X86_PF_ERR_WRITE) != 0)
            {
              pf_flags |= vm_pf_flags::WRITE;
            }
          else
            {
              pf_flags |= vm_pf_flags::READ;
            }

          if (vm_handle_page_fault (cr2, pf_flags, from_user, frame) == LX_OK)
            {
              return;
            }

          if (!from_user)
            {
              const auto fixup = arch_kernel_fixup_lookup (frame->rip);
              if (fixup.has_value ())
                {
                  frame->rip = *fixup;
                  return;
                }
              fatal_exception (frame, cr2);
            }

          if (arch_user_exception_dispatch (static_cast<uint32_t> (vec), cr2,
                                            frame)
              == LX_OK)
            {
              return;
            }
          fatal_exception (frame, cr2);
        }

      if (from_user && exc != arch::x86_interrupt::NMI
          && exc != arch::x86_interrupt::DOUBLE_FAULT
          && exc != arch::x86_interrupt::MACHINE_CHECK)
        {
          if (arch_user_exception_dispatch (static_cast<uint32_t> (vec), 0,
                                            frame)
              == LX_OK)
            {
              return;
            }
        }

      fatal_exception (frame, 0);
    }

  // Spurious LAPIC vector MUST NOT send EOI per Intel SDM Vol. 3A §10.9.
  if (vec == X86_VEC_LAPIC_SPURIOUS) [[unlikely]]
    {
      return;
    }

  irq_enter ();

  if (vec == X86_VEC_LAPIC_TIMER)
    {
      lapic_eoi ();
      x86_timer_irq_handler ();
    }
  else if (vec >= X86_VEC_IPI_RESCHED && vec <= X86_VEC_IPI_HALT)
    {
      lapic_eoi ();
      ipi_handle_local ();
    }
  else if (vec == X86_VEC_LAPIC_ERROR)
    {
      KLOG_ERR ("x86_64 LAPIC error interrupt on cpu %u", cur_cpu ()->cpu_id);
      lapic_eoi ();
    }
  else if (vec <= X86_VEC_EXTERNAL_MAX)
    {
      const uint32_t encoded
          = g_vec_to_irq_plus1[vec].load (ktl::memory_order_acquire);
      if (encoded != VEC_UNBOUND && (encoded - 1u) < MAX_IRQS)
        {
          irq_dispatch (encoded - 1u);
        }
      else
        {
          lapic_eoi ();
        }
    }
  else
    {
      lapic_eoi ();
    }

  irq_exit (prev_irqs_enabled);
}
