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
// x86-64 per-CPU GDT/TSS setup and shared 256-entry 64-bit IDT initialization
// built on lib/arch/x86/descriptor.h primitives.

#include <arch/segments.h>
#include <arch/trap.h>

#include <ktl/array.h>
#include <ktl/span.h>
#include <lib/arch/x86/descriptor.h>
#include <lib/arch/x86/interrupt.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>

extern "C" const ktl::array<uintptr_t, 256> X86_ISR_TABLE;
static_assert (sizeof (X86_ISR_TABLE) == 256 * sizeof (uintptr_t));

namespace
{

// Per-CPU GDT layout matching X86_* selector offsets in arch/segments.h:
//   0x00: null
//   0x08: kernel 64-bit code (DPL=0)
//   0x10: kernel data        (DPL=0)
//   0x18: user data          (DPL=3)
//   0x20: user 64-bit code   (DPL=3)
//   0x28: 16-byte 64-bit TSS descriptor
struct alignas (CACHE_LINE_SIZE) x86_cpu_gdt
{
  arch::desc32 null_desc{};
  arch::desc32 kernel_code{};
  arch::desc32 kernel_data{};
  arch::desc32 user_data{};
  arch::desc32 user_code{};
  arch::system_segment_desc64 tss_desc{};
};

static_assert (offsetof (x86_cpu_gdt, kernel_code) == X86_KERNEL_CS);
static_assert (offsetof (x86_cpu_gdt, kernel_data) == X86_KERNEL_DS);
static_assert (offsetof (x86_cpu_gdt, user_data) == (X86_USER_DS & ~3u));
static_assert (offsetof (x86_cpu_gdt, user_code) == (X86_USER_CS & ~3u));
static_assert (offsetof (x86_cpu_gdt, tss_desc) == X86_TSS_SEL);

alignas (4096) constinit ktl::array<arch::system_segment_desc64, 256> g_idt{};
alignas (CACHE_LINE_SIZE) constinit ktl::array<x86_cpu_gdt, MAX_CPUS> g_gdts{};
alignas (
    CACHE_LINE_SIZE) constinit ktl::array<x86_cpu_tss_block, MAX_CPUS> g_tss{};

void
idt_set_gate (uint8_t vec, uintptr_t handler, uint8_t ist,
              uint8_t dpl) noexcept
{
  arch::system_segment_desc64 gate{};
  gate.set_offset (handler)
      .set_selector (X86_KERNEL_CS)
      .set_ist (ist)
      .set_type (arch::system_segment_desc64::segment_type::INTERRUPT_GATE)
      .set_dpl (dpl)
      .set_present (true);
  g_idt[vec] = gate;
}

} // namespace

void
x86_gdt_tss_init_cpu (cpu_id_t cpu_id, uintptr_t rsp0, uintptr_t ist_df,
                      uintptr_t ist_nmi, uintptr_t ist_mce,
                      uintptr_t irq_stack_top) noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (cpu_id < MAX_CPUS);
  LX_ASSERT ((irq_stack_top & 0xfu) == 0);

  x86_cpu_tss_block &block = g_tss[cpu_id];
  block = {};
  x86_tss &tss = block.tss;
  tss.rsp0 = rsp0;
  tss.ist[X86_IST_DOUBLE_FAULT - 1] = ist_df;
  tss.ist[X86_IST_NMI - 1] = ist_nmi;
  tss.ist[X86_IST_MCE - 1] = ist_mce;
  tss.io_port_bitmap_base = sizeof (x86_tss);
  block.irq_stack_top = irq_stack_top;

  x86_cpu_gdt &gdt = g_gdts[cpu_id];
  gdt = {};

  gdt.kernel_code.make_code64 ().set_dpl (0);
  gdt.kernel_data.make_flat ().set_type (arch::desc32::DATA_RW).set_dpl (0);
  gdt.user_data.make_flat ().set_type (arch::desc32::DATA_RW).set_dpl (3);
  gdt.user_code.make_code64 ().set_dpl (3);

  gdt.tss_desc.set_base (reinterpret_cast<uint64_t> (&tss))
      .set_limit (sizeof (x86_tss) - 1)
      .set_type (arch::system_segment_desc64::segment_type::TSS_AVAILABLE)
      .set_dpl (0)
      .set_present (true);

  const arch::aligned_gdt_register64 gdtr (
      arch::gdt_register64::make (ktl::span (&gdt, 1)));

  __asm__ __volatile__ ("lgdt %0\n\t"
                        "pushq %1\n\t"
                        "leaq 1f(%%rip), %%rax\n\t"
                        "pushq %%rax\n\t"
                        "lretq\n\t"
                        "1:\n\t"
                        "movw %2, %%ds\n\t"
                        "movw %2, %%es\n\t"
                        "movw %2, %%ss\n\t"
                        :
                        : "m"(gdtr.reg), "i"(X86_KERNEL_CS),
                          "r"(static_cast<uint16_t> (X86_KERNEL_DS))
                        : "rax", "memory");
  __asm__ __volatile__ ("ltr %0" ::"r"(static_cast<uint16_t> (X86_TSS_SEL))
                        : "memory");

  cur_cpu ()->arch.tss = &tss;
}

void
x86_set_irq_stack_top (cpu_id_t cpu_id, uintptr_t irq_stack_top) noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (cpu_id < MAX_CPUS);
  LX_ASSERT ((irq_stack_top & 0xfu) == 0);
  g_tss[cpu_id].irq_stack_top = irq_stack_top;
}

void
x86_idt_init () noexcept
{
  for (uint32_t v = 0; v < 256; ++v)
    {
      uint8_t ist = X86_IST_NONE;
      uint8_t dpl = 0;
      switch (static_cast<arch::x86_interrupt> (v))
        {
        case arch::x86_interrupt::DOUBLE_FAULT:
          ist = X86_IST_DOUBLE_FAULT;
          break;
        case arch::x86_interrupt::NMI:
          ist = X86_IST_NMI;
          break;
        case arch::x86_interrupt::MACHINE_CHECK:
          ist = X86_IST_MCE;
          break;
        case arch::x86_interrupt::BREAKPOINT:
          dpl = 3;
          break;
        default:
          break;
        }
      idt_set_gate (static_cast<uint8_t> (v), X86_ISR_TABLE[v], ist, dpl);
    }
}

void
x86_idt_load_cpu () noexcept
{
  const arch::aligned_gdt_register64 idtr (
      arch::gdt_register64::make (ktl::span (g_idt)));
  __asm__ __volatile__ ("lidt %0" ::"m"(idtr.reg) : "memory");
}
