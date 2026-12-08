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

#ifndef LIB_ARCH_RISCV64_SBI_H
#define LIB_ARCH_RISCV64_SBI_H

// RISC-V Supervisor Binary Interface Specification
//
// https://github.com/riscv-non-isa/riscv-sbi-doc/blob/master/riscv-sbi.adoc

#include <stdint.h>

namespace arch
{

// This provides enums and types for the SBI ABI.
// See <lib/arch/riscv64/sbi-call.h> for functions.

enum class riscv_sbi_error : intptr_t
{
  SUCCESS = 0,
  FAILED = -1,
  NOT_SUPPORTED = -2,
  INVALID_PARAM = -3,
  DENIED = -4,
  INVALID_ADDRESS = -5,
  ALREADY_AVAILABLE = -6,
  ALREADY_STARTED = -7,
  ALREADY_STOPPED = -8,
  NO_SHMEM = -9,
};

struct riscv_sbi_ret
{
  riscv_sbi_error error;
  intptr_t value;
};

enum class riscv_sbi_eid : uint32_t
{
  BASE = 0x10,
  TIMER = 0x54494d45,        // 'TIME'
  IPI = 0x735049,            // 'sPI'
  RFENCE = 0x52464e43,       // 'RFNC'
  HART = 0x48534d,           // 'HSM'
  SYSTEM_RESET = 0x53525354, // 'SRST'
  PMU = 0x504D55,            // 'PMU'
  DBCN = 0x4442434e,         // 'DBCN'
  SUSP = 0x53555350,         // 'SUSP'
  CPPC = 0x43505043,         // 'CPPC'

  FIRST_EXPERIMENTAL = 0x08000000,
  LAST_EXPERIMENTAL = 0x08ffffff,

  FIRST_VENDOR = 0x09000000,
  LAST_VENDOR = 0x09ffffff,

  FIRST_FIRMWARE = 0x0a000000,
  LAST_FIRMWARE = 0x0affffff,
};

// Base Extension (riscv_sbi_eid::BASE) FIDs
enum class riscv_sbi_base : uint32_t
{
  GET_SPEC_VERSION = 0,
  GET_IMPL_ID = 1,
  GET_IMPL_VERSION = 2,
  PROBE_EXTENSION = 3,
  GET_MVENDORID = 4,
  GET_MARCHID = 5,
  GET_MIMPID = 6,
};

// Timer Extension (riscv_sbi_eid::TIMER) FIDs
enum class riscv_sbi_timer : uint32_t
{
  SET_TIMER = 0,
};

// IPI Extension (riscv_sbi_eid::IPI) FIDs
enum class riscv_sbi_ipi : uint32_t
{
  SEND_IPI = 0,
};

// Remote Fence Extension (riscv_sbi_eid::RFENCE) FIDs
enum class riscv_sbi_rfence : uint32_t
{
  FENCE_I = 0,
  SFENCE_VMA = 1,
  SFENCE_VMA_ASID = 2,
  HFENCE_GVMA_VID = 3,
  HFENCE_GVMA = 4,
  HFENCE_VVMA_ASID = 5,
  HFENCE_VVMA = 6,
};

// Hart State Management Extension (riscv_sbi_eid::HART) FIDs
enum class riscv_sbi_hart : uint32_t
{
  START = 0,
  STOP = 1,
  GET_STATUS = 2,
  SUSPEND = 3,
};

enum class riscv_sbi_hart_state : uint32_t
{
  STARTED = 0,
  STOPPED = 1,
  START_PENDING = 2,
  STOP_PENDING = 3,
  SUSPENDED = 4,
  SUSPEND_PENDING = 5,
  RESUME_PENDING = 6,
};

// System Reset Extension (riscv_sbi_eid::SYSTEM_RESET) FIDs
enum class riscv_sbi_system_reset : uint32_t
{
  SYSTEM_RESET = 0,
};

enum class riscv_sbi_reset_type : uint32_t
{
  SHUTDOWN = 0,
  COLD_REBOOT = 1,
  WARM_REBOOT = 2,

  FIRST_RESERVED = 3,
  LAST_RESERVED = 0xefffffff,

  FIRST_VENDOR = 0xf0000000,
  LAST_VENDOR = 0xffffffff,
};

enum class riscv_sbi_reset_reason : uint32_t
{
  NONE = 0,
  SYSTEM_FAILURE = 1,

  FIRST_RESERVED = 2,
  LAST_RESERVED = 0xdfffffff,

  FIRST_SBI_IMPL = 0xe0000000,
  LAST_SBI_IMPL = 0xefffffff,

  FIRST_VENDOR = 0xf0000000,
  LAST_VENDOR = 0xffffffff,
};

// Debug Console Extension (riscv_sbi_eid::DBCN) FIDs
enum class riscv_sbi_dbcn : uint32_t
{
  WRITE = 0,
  READ = 1,
  WRITE_BYTE = 2,
};

using hart_id = uint64_t;
using hart_mask = uintptr_t;
using hart_mask_base = uintptr_t;

} // namespace arch

#endif // LIB_ARCH_RISCV64_SBI_H
