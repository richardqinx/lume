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
static_assert (offsetof (cpu_local, irq_depth) == X86_CPU_IRQ_DEPTH);
static_assert (offsetof (cpu_local, arch) + offsetof (arch_cpu_state, tss)
               == X86_CPU_TSS);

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

constinit irq_spin_lock g_nmi_reg_lock{};
constinit ktl::array<ktl::atomic<x86_nmi_handler_t>, MAX_X86_NMI_HANDLERS>
    g_nmi_handlers{};
static_assert (ktl::atomic<x86_nmi_handler_t>::is_always_lock_free);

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
x86_alloc_external_vector_block (uint32_t base_global_irq,
                                 uint32_t count) noexcept
{
  if (count == 0 || count > 32 || (count & (count - 1u)) != 0
      || base_global_irq >= MAX_IRQS || count > (MAX_IRQS - base_global_irq))
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  irq_spin_lock_guard guard (&g_vec_alloc_lock);
  // X86_VEC_EXTERNAL_BASE (32) is already aligned to every power-of-two <= 32.
  for (uint32_t base = X86_VEC_EXTERNAL_BASE;
       base + count - 1u <= X86_VEC_EXTERNAL_MAX; base += count)
    {
      bool all_free = true;
      for (uint32_t i = 0; i < count; ++i)
        {
          if (g_vec_used[base + i])
            {
              all_free = false;
              break;
            }
        }
      if (!all_free)
        {
          continue;
        }
      for (uint32_t i = 0; i < count; ++i)
        {
          g_vec_used[base + i] = true;
          g_vec_to_irq_plus1[base + i].store (base_global_irq + i + 1u,
                                              ktl::memory_order_release);
        }
      return lx::ok (static_cast<uint8_t> (base));
    }
  return lx::error (LX_ERR_NO_RESOURCES);
}

void
x86_free_external_vector_block (uint8_t base_vec, uint32_t count) noexcept
{
  if (count == 0 || base_vec < X86_VEC_EXTERNAL_BASE)
    {
      return;
    }
  const uint32_t end = static_cast<uint32_t> (base_vec) + count;
  if (end - 1u > X86_VEC_EXTERNAL_MAX)
    {
      return;
    }

  irq_spin_lock_guard guard (&g_vec_alloc_lock);
  for (uint32_t v = base_vec; v < end; ++v)
    {
      g_vec_to_irq_plus1[v].store (VEC_UNBOUND, ktl::memory_order_release);
      g_vec_used[v] = false;
    }
}

lx::result<uint8_t>
x86_alloc_external_vector (uint32_t global_irq) noexcept
{
  return x86_alloc_external_vector_block (global_irq, 1);
}

void
x86_free_external_vector (uint8_t vec) noexcept
{
  x86_free_external_vector_block (vec, 1);
}

lx_status_t
x86_register_nmi_handler (x86_nmi_handler_t handler) noexcept
{
  if (handler == nullptr)
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_spin_lock_guard guard (&g_nmi_reg_lock);
  uint32_t free_slot = MAX_X86_NMI_HANDLERS;
  for (uint32_t i = 0; i < MAX_X86_NMI_HANDLERS; ++i)
    {
      const x86_nmi_handler_t cur
          = g_nmi_handlers[i].load (ktl::memory_order_relaxed);
      if (cur == handler)
        {
          return LX_ERR_ALREADY_EXISTS;
        }
      if (cur == nullptr && free_slot == MAX_X86_NMI_HANDLERS)
        {
          free_slot = i;
        }
    }
  if (free_slot == MAX_X86_NMI_HANDLERS)
    {
      return LX_ERR_NO_RESOURCES;
    }
  g_nmi_handlers[free_slot].store (handler, ktl::memory_order_release);
  return LX_OK;
}

lx_status_t
x86_unregister_nmi_handler (x86_nmi_handler_t handler) noexcept
{
  if (handler == nullptr)
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_spin_lock_guard guard (&g_nmi_reg_lock);
  for (uint32_t i = 0; i < MAX_X86_NMI_HANDLERS; ++i)
    {
      if (g_nmi_handlers[i].load (ktl::memory_order_relaxed) == handler)
        {
          g_nmi_handlers[i].store (nullptr, ktl::memory_order_release);
          return LX_OK;
        }
    }
  return LX_ERR_NOT_FOUND;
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
      if (exc == arch::x86_interrupt::NMI)
        {
          // Lock-free dispatch on NMI IST stack (never acquire a spinlock!).
          bool handled = false;
          for (uint32_t i = 0; i < MAX_X86_NMI_HANDLERS; ++i)
            {
              const x86_nmi_handler_t fn
                  = g_nmi_handlers[i].load (ktl::memory_order_acquire);
              if (fn != nullptr && fn (frame))
                {
                  handled = true;
                }
            }
          if (handled)
            {
              return;
            }
          fatal_exception (frame, 0);
        }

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
