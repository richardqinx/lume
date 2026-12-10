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
 * Adapted from Fuchsia Zircon's hwreg/x86msr.h (BSD-style license).
 */
// x86 Model-Specific Register (MSR) I/O provider for hwreg.

#ifndef HWREG_X86MSR_H
#define HWREG_X86MSR_H

#include <lib/hwreg/internal.h>
#include <stdint.h>

#if !defined(__x86_64__) && !defined(__i386__)
#error "<lib/hwreg/x86msr.h> is for x86 only"
#endif

namespace hwreg
{

// This can be passed to read_from and write_to methods. The register_addr
// object holds the whole msr number.
struct x86_msr_io
{
  template <typename IntType>
  void
  write (IntType value, uint32_t msr) const noexcept
  {
    static_assert (internal::is_supported_int<IntType>::value,
                   "unsupported register access width");
    uint64_t v = static_cast<uint64_t> (value);
    // The high-order 32 bits of each register are ignored so they need not be
    // cleared. uintptr_t is 32 bits on x86-32 so that values will match the
    // register size, but 64 bits on x86-64 so that the compiler doesn't think
    // it needs to add an instruction to clear the high bits.
    uintptr_t lo = static_cast<uintptr_t> (v);
    uintptr_t hi = static_cast<uintptr_t> (v >> 32);
    __asm__ volatile ("wrmsr" : : "c"(msr), "a"(lo), "d"(hi));
  }

  template <typename IntType>
  [[nodiscard]] IntType
  read (uint32_t msr) const noexcept
  {
    static_assert (internal::is_supported_int<IntType>::value,
                   "unsupported register access width");
    uint32_t lo = 0;
    uint32_t hi = 0;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return static_cast<IntType> ((static_cast<uint64_t> (hi) << 32) | lo);
  }
};

} // namespace hwreg

#endif // HWREG_X86MSR_H
