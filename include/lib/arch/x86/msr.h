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
// Copyright 2020 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_MSR_H
#define LIB_ARCH_X86_MSR_H

// This provides access to x86 Model-Specific Registers (MSRs).
// It defines the constants for the MSR identifiers and it defines
// hwreg types to represent the bit layouts.

#ifdef __ASSEMBLER__ // clang-format off

#ifdef __x86_64__
// Writes %rax to the given MSR, which should be the bare constant.
// Clobbers %rcx and %rdx.
.macro wrmsr64 msr
  mov $\msr, %ecx
  mov %rax, %rdx
  shr $32, %rdx
  wrmsr
.endm

// Reads the given MSR, which should be the bare constant, into %rax.
// Clobbers %rcx and %rdx.
.macro rdmsr64 msr
  mov $\msr, %ecx
  rdmsr
  shl $32, %rdx
  or %rdx, %rax
.endm

#endif  // __x86_64__

#if defined(__x86_64__) || defined(__i386__)
// Writes %eax to the given MSR, which should be the bare constant.
// Clobbers %ecx and %edx.
.macro wrmsr32 msr
  mov $\msr, %ecx
  xor %edx, %edx
  wrmsr
.endm
#endif  // __x86_64__ || __i386__

// This generated header provides `#define MSR_NAME ...` constants for
// the x86_msr::NAME values below.
#include <lib/arch/x86/msr-asm.h>

#else // clang-format on

#include <lib/arch/hwreg.h>
#include <stdint.h>

namespace arch
{

// MSR identifiers.  These use the ALL_CAPS name style to be consistent with
// the Intel manuals.  The generated header <lib/arch/x86/msr-asm.h> contains
// macros for `MSR_<name>` so these constants can be used in assembly code.
enum class x86_msr : uint32_t
{
  IA32_EFER = 0xc000'0080, // Extended Feature Enable Register

  IA32_FS_BASE = 0xc000'0100,        // Current %fs.base value.
  IA32_GS_BASE = 0xc000'0101,        // Current %gs.base value.
  IA32_KERNEL_GS_BASE = 0xc000'0102, // %gs.base value after `swapgs`.

  IA32_SPEC_CTRL = 0x0000'0048, // Speculation control.
  IA32_PRED_CMD = 0x0000'0049,  // Prediction commands.

  IA32_ARCH_CAPABILITIES = 0x0000'010a, // Enumeration of architectural features.

  IA32_TSX_CTRL = 0x0000'0122,    // TSX control.
  IA32_MISC_ENABLE = 0x0000'01a0, // Miscellaneous processor features.

  IA32_DEBUGCTL = 0x0000'01d9, // Debug control.

  IA32_PERF_CAPABILITIES = 0x0000'0345, // Performance monitoring features available.

  // Related to Last Branch Records.
  MSR_LBR_SELECT = 0x0000'01c8,     // Control register for the LBR feature
  MSR_LASTBRANCH_TOS = 0x0000'01c9, // Current top of stack of LBRs.
  MSR_LASTBRANCH_0_FROM_IP = 0x0000'0680, // Source information of 0th LBR.
  MSR_LASTBRANCH_0_TO_IP = 0x0000'06c0, // Destination information of 0th LBR.
  MSR_LBR_INFO_0 = 0x0000'0dc0,         // Additional information of 0th LBR.

  // Sparsely documented, non-architectural AMD MSRs.
  MSRC001_0015 = 0xc001'0015,       // AMD Hardware Configuration.
  MSR_VIRT_SPEC_CTRL = 0xc001'011f, // Virtualized speculation control.
  MSRC001_1020 = 0xc001'1020,       // AMD load-store configuration.
  MSRC001_1028 = 0xc001'1028,
  MSRC001_1029 = 0xc001'1029,
  MSRC001_102D = 0xc001'102d,
};

// A convenience class to inherit from in defining MSR register types. Gives a
// cleaner and more compact definition.
template <typename value_type, x86_msr Msr>
struct x86_msr_base
    : public hwreg::register_base<value_type, uint64_t, enable_printer>
{
  static auto
  get ()
  {
    return hwreg::register_addr<value_type> (static_cast<uint32_t> (Msr));
  }
};

} // namespace arch

#endif // __ASSEMBLER__

#endif // LIB_ARCH_X86_MSR_H
