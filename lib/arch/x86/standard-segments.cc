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
// Copyright 2021 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#include <lib/arch/x86/descriptor-regs.h>
#include <lib/arch/x86/standard-segments.h>
#include <lume/assert.h>

namespace arch
{

void
x86_standard_segments::init ()
{
  m_gdt.code64.make_code64 (); // Initialize code segment.

  m_gdt
      .tss64 // Initialize TSS.
      .set_present (true)
      .set_type (arch::system_segment_desc64::segment_type::TSS_AVAILABLE)
      .set_base (reinterpret_cast<uintptr_t> (&m_tss))
      .set_limit (sizeof (m_tss) - 1);
}

arch::gdt_register64
x86_standard_segments::gdt_pointer ()
{
  return gdt_register64::make (ktl::span{ &m_gdt, 1 });
}

#ifdef __x86_64__
void
x86_standard_segments::load ()
{
  // Initialize the tables.
  init ();

  // Clear to a safely invalid LDT so any segment selectors with the LDT bit
  // set will cause a GPF rather than looking at any bogus table contents.
  arch::disable_ldt ();

  // Install the new GDT.
  arch::load_gdt ({ gdt_pointer () });

  // Switch to the code segment descriptor in the new GDT.
  arch::load_code_segment_selector (CS64);

  // Install the new Task State Segment.
  arch::load_task_register64 (TR64);
}
#endif

void
x86_standard_segments::load (uintptr_t entry, uintptr_t arg)
{
  // Initialize the tables.
  init ();

#ifdef __x86_64__

  // Clear to a safely invalid LDT so any segment selectors with the LDT bit
  // set will cause a GPF rather than looking at any bogus table contents.
  arch::disable_ldt ();

  // Install the new GDT.
  arch::load_gdt ({ gdt_pointer () });

  // Install the new Task State Segment.
  arch::load_task_register64 (TR64);

  // Clear %ss in case it refers to an old segment that's now invalid.
  __asm__ volatile ("mov %0, %%ss" : : [zero] "r"(0));

  // Do a far jump via far return since AMD processors don't handle 64-bit
  // offsets in ljmpq.  It's OK that this clobbers the stack because it never
  // returns anyway.  The frame pointer is cleared to avoid leaving any
  // misleading breadcrumbs for the new code.
  __asm__ volatile (
#if defined(__GCC_HAVE_DWARF2_CFI_ASM) && defined(__ELF__)
      R"""(
      push %[cs]
      .cfi_adjust_cfa_offset 8
      push %[pc]
      .cfi_adjust_cfa_offset 8
      xor %%ebp, %%ebp
      lretq
      .cfi_adjust_cfa_offset -16
      )"""
#else
      R"""(
      push %[cs]
      push %[pc]
      xor %%ebp, %%ebp
      lretq
      )"""
#endif
      :
      :
      [cs] "ir"(static_cast<uintptr_t> (CS64.raw)), [pc] "ir"(entry), // lretq
      "S"(arg)                                                        // %rsi
      : "cc", "memory");

#else

  // In 32-bit mode, load the GDT and jump into the new code segment all in one
  // asm() since we can't mix 32-bit and 64-bit code from the compiler.
  const auto gdt64 = gdt_pointer ();
  const struct
  {
    [[gnu::packed, gnu::aligned (2)]] uint16_t limit;
    [[gnu::packed, gnu::aligned (2)]] uint32_t base;
  } gdt_ptr = { gdt64.limit, static_cast<uint32_t> (gdt64.base) };
  LX_ASSERT (gdt_ptr.base == gdt64.base);

  // Clear the stack and frame pointers so no misleading breadcrumbs are left.
  // But do those last in case the input operands use them.
  __asm__ volatile (
      R"""(
      cld
      cli
      lgdt %[gdt]
      ljmpl %w[cs], $0f
0:    .code64
      ltr %w[tr]
      xor %%ebp, %%ebp
      xor %%esp, %%esp
      mov %%ebp, %%ss
      jmp *%%rax
      .code32
      )"""
      :
      : [gdt] "m"(gdt_ptr),             // lgdt
        [tr] "r"(TR64.raw), "m"(m_tss), // ltr
        [cs] "i"(CS64.raw),             // ljmp
        "a"(entry),                     // jmp *%rax
        "S"(arg)                        // %rsi
      : // The blanket "memory" clobber ensures that any stores to data
      // pointed to by the argument register, or the image itself, has
      // certainly been written first and not considered a dead store.
      "memory");

#endif

  __builtin_unreachable ();
}

} // namespace arch
