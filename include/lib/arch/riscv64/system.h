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
// Copyright 2023 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_RISCV64_SYSTEM_H
#define LIB_ARCH_RISCV64_SYSTEM_H

#include <lib/arch/hwreg.h>
#include <lib/arch/sysreg.h>

namespace arch
{

struct riscv_sstatus : public sys_reg_base<riscv_sstatus, uint64_t>
{
  enum class xlen : uint64_t
  {
    VALUE_32 = 1,
    VALUE_64 = 2,
    VALUE_128 = 3,
  };

  enum class ext_state : uint64_t
  {
    OFF = 0,     // Off (FS, VS); All off (XS)
    INITIAL = 1, // Initial (FS, VS); None dirty or clean, some on (XS)
    CLEAN = 2,   // Clean (FS, VS); None dirty, some clean (XS)
    DIRTY = 3,   // Dirty (FS, VS); Some dirty (XS)
  };

  // Bits omitted here are all WPRI (Reserved Writes Preserve Values, Reads
  // Ignore Values): only the exact values read from them should ever be
  // written back; writing other values may have no effect or may be invalid.

  DEF_BIT (63, sd);                       // State Dirty
  DEF_ENUM_FIELD (xlen, 33, 32, uxl);     // UXLEN
  DEF_BIT (19, mxr);                      // Make eXecutable Readable
  DEF_BIT (18, sum);                      // Supervisor User Memory
  DEF_ENUM_FIELD (ext_state, 16, 15, xs); // other eXtension State
  DEF_ENUM_FIELD (ext_state, 14, 13, fs); // F extension State
  DEF_ENUM_FIELD (ext_state, 10, 9, vs);  // V extension State
  DEF_BIT (8, spp);                       // Supervisor Previous Privilege
  DEF_BIT (6, ube);                       // User Big-Endian
  DEF_BIT (5, spie); // Supervisor Previous Interrupt Enable
  DEF_BIT (1, sie);  // Supervisor Interrupt Enable
};
ARCH_RISCV64_SYSREG (riscv_sstatus, "sstatus");

struct riscv_stvec : public sys_reg_base<riscv_stvec, uint64_t>
{
  enum class mode_type : uint64_t
  {
    DIRECT = 0,
    VECTORED = 1,
  };

  DEF_UNSHIFTED_FIELD (63, 2, base);
  DEF_ENUM_FIELD (mode_type, 1, 0, mode);
};
ARCH_RISCV64_SYSREG (riscv_stvec, "stvec");

struct riscv_scause : public sys_reg_base<riscv_scause, uint64_t>
{
  // exception_code values when interrupt is set.
  enum interrupt_exception : uint64_t
  {
    SOFTWARE_INTERRUPT = 1,
    TIMER_INTERRUPT = 5,
    EXTERNAL_INTERRUPT = 9,
  };

  // exception_code values when interrupt is clear.
  enum exception : uint64_t
  {
    INSTRUCTION_ADDRESS_MISALIGNED = 0,
    INSTRUCTION_ACCESS_FAULT = 1,
    ILLEGAL_INSTRUCTION = 2,
    BREAKPOINT = 3,
    LOAD_ADDRESS_MISALIGNED = 4,
    LOAD_ACCESS_FAULT = 5,
    STORE_ADDRESS_MISALIGNED = 6,
    STORE_ACCESS_FAULT = 7,
    ECALL_UMODE = 8,
    ECALL_SMODE = 9,
    INSTRUCTION_PAGE_FAULT = 12,
    LOAD_PAGE_FAULT = 13,
    STORE_PAGE_FAULT = 15,
  };

  DEF_BIT (63, interrupt);
  DEF_FIELD (62, 0, exception_code);

  const char *
  description () const
  {
    if (interrupt ())
      {
        switch (static_cast<interrupt_exception> (exception_code ()))
          {
          case SOFTWARE_INTERRUPT:
            return "Supervisor software interrupt";
          case TIMER_INTERRUPT:
            return "Supervisor timer interrupt";
          case EXTERNAL_INTERRUPT:
            return "Supervisor external interrupt";
          }
        return "Unknown interrupt";
      }
    switch (static_cast<exception> (exception_code ()))
      {
      case INSTRUCTION_ADDRESS_MISALIGNED:
        return "Instruction address misaligned";
      case INSTRUCTION_ACCESS_FAULT:
        return "Instruction access fault";
      case ILLEGAL_INSTRUCTION:
        return "Illegal instruction";
      case BREAKPOINT:
        return "Breakpoint";
      case LOAD_ADDRESS_MISALIGNED:
        return "Load address misaligned";
      case LOAD_ACCESS_FAULT:
        return "Load access fault";
      case STORE_ADDRESS_MISALIGNED:
        return "Store/AMO address misaligned";
      case STORE_ACCESS_FAULT:
        return "Store/AMO access fault";
      case ECALL_UMODE:
        return "Environment call from U-mode";
      case ECALL_SMODE:
        return "Environment call from S-mode";
      case INSTRUCTION_PAGE_FAULT:
        return "Instruction page fault";
      case LOAD_PAGE_FAULT:
        return "Load page fault";
      case STORE_PAGE_FAULT:
        return "Store/AMO page fault";
      }
    return "Unknown exception";
  }
};
ARCH_RISCV64_SYSREG (riscv_scause, "scause");

struct riscv_stval : public sys_reg_base<riscv_stval, uint64_t>
{
  DEF_FIELD (63, 0, value);
};
ARCH_RISCV64_SYSREG (riscv_stval, "stval");

} // namespace arch

#endif // LIB_ARCH_RISCV64_SYSTEM_H
