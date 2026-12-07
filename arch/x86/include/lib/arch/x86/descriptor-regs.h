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

#ifndef LIB_ARCH_X86_TARGET_X86_DESCRIPTOR_REGS_H
#define LIB_ARCH_X86_TARGET_X86_DESCRIPTOR_REGS_H

#include <lib/arch/x86/descriptor.h>
#include <lume/assert.h>

namespace arch
{

// Load the system Task Register.
//
// `selector` should be an index in the GDT containing a system_segment_desc64 entry of type
// segment_type::TSS_AVAILABLE.
inline void
load_task_register64 (segment_selector selector)
{
  // Load the task register.
  __asm__ __volatile__ (
      "ltr %w0"
      : /* no outputs */
      : "r"(selector.raw)
      : "memory" // Ensure compiler writes out changes to GDT/TSS.
  );
}

// Load the x86-64 GDT register to the given value.
inline void
load_gdt (const gdt_register64 &gdt)
{
  // Load the GDT.
  __asm__ __volatile__ (
      "lgdt %0"
      : /* no outputs */
      : "m"(gdt)
      : "memory" // Ensure compiler writes out changes to GDT.
  );
}
inline void
load_gdt (const aligned_gdt_register64 &gdt)
{
  load_gdt (gdt.reg);
}

// Load the x86-64 IDT register to the given value.
inline void
load_idt (const gdt_register64 &idt)
{
  __asm__ __volatile__ (
      "lidt %0"
      : /* no outputs */
      : "m"(idt)
      : "memory" // Ensure compiler writes out changes to IDT.
  );
}
inline void
load_idt (const aligned_gdt_register64 &idt)
{
  load_idt (idt.reg);
}

// Activate the given code selector and data selector.
//
// The two selectors should be indexes into the currently loaded GDT.
extern "C" void load_code_segment_selector (segment_selector code_segment);

// Load the Local Descriptor Table reg (LDTR).
//
// `selector` can be null or a GDT selector for a valid ring 0 data segment.
// If the selector is valid, the base address and limit for the LDT are loaded
// from the GDT descriptor chosen by this selector.  If the selector is null,
// the LDT is disabled.
inline void
load_ldt (segment_selector selector)
{
  __asm__ __volatile__ ("lldt %0" : : "rm"(selector.raw));
}

// Disable the LDT.  Any future use of segment selectors with the LDT bit set
// produces an immediate #GP fault without examining any table in memory.
inline void
disable_ldt ()
{
  load_ldt ({});
}

} // namespace arch

#endif // LIB_ARCH_X86_TARGET_X86_DESCRIPTOR_REGS_H
