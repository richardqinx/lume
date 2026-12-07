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

#ifndef LIB_ARCH_X86_TARGET_X86_STANDARD_SEGMENTS_H
#define LIB_ARCH_X86_TARGET_X86_STANDARD_SEGMENTS_H

#include <lib/arch/x86/descriptor.h>

#include <ktl/type_traits.h>

namespace arch
{

// This defines the standard x86-64 segmentation setup for 64-bit code only.
// This is default-constructible without static constructors.
class x86_standard_segments
{
public:
  // Install the new GDT and TSS and switch to the new 64-bit code segment.
  // (This is only provided on actual x86-64 hardware.)
  void load ();

  // Install the new GDT and TSS and switch to the new 64-bit code segment at
  // the given absolute entry point, with the argument value in %rsi.
  // (This is only provided on actual x86 hardware, both 64-bit and 32-bit.)
  [[noreturn]] void load (uintptr_t entry, uintptr_t arg);

  constexpr task_state_segment64 &
  tss ()
  {
    return m_tss;
  }
  constexpr const task_state_segment64 &
  tss () const
  {
    return m_tss;
  }

  static constexpr system_segment_desc64
  make_interrupt_gate (uint64_t entry, uint8_t ist = 0)
  {
    return system_segment_desc64 ()
        .set_present (true)
        .set_type (system_segment_desc64::segment_type::INTERRUPT_GATE)
        .set_selector (CS64.raw)
        .set_offset (entry)
        .set_ist (ist);
  }

private:
  struct gdt64
  {
    desc32 null;                 // Null descriptor.
    desc32 code64;               // 64-bit code descriptor.
    system_segment_desc64 tss64; // 64-bit TSS descriptor (double slot).
  };
  static_assert (ktl::is_standard_layout_v<gdt64>);

  // Return the %cs selector for 64-bit code.
  static constexpr auto CS64 = segment_selector::from_gdt_index (
      offsetof (gdt64, code64) / sizeof (desc32));

  // Return the TSS selector for LTR.
  static constexpr auto TR64 = segment_selector::from_gdt_index (
      offsetof (gdt64, tss64) / sizeof (desc32));

  void init ();

  // Return the GDT pointer to load with LGDT.
  gdt_register64 gdt_pointer ();

  gdt64 m_gdt{};
  task_state_segment64 m_tss{};
};

} // namespace arch

#endif // LIB_ARCH_X86_TARGET_X86_STANDARD_SEGMENTS_H
