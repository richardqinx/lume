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

#ifndef LIB_ARCH_RISCV64_TARGET_RISCV64_SBI_CALL_H
#define LIB_ARCH_RISCV64_TARGET_RISCV64_SBI_CALL_H

// RISC-V Supervisor Binary Interface Specification
//
// https://github.com/riscv-non-isa/riscv-sbi-doc/blob/master/riscv-sbi.adoc

#include <lib/arch/riscv64/sbi.h>

#include <stdint.h>

namespace arch
{

// This provides generic arch::sbi_call<EID, FID> calls for any number of
// integer arguments.  Convenience functions using these are defined below in
// the arch::riscv_sbi:: namespace.

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call ()
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a1 __asm__ ("a1");
  __extension__ register uintptr_t a0 __asm__ ("a0");
  __asm__ volatile ("ecall\n"
                    : "=r"(a0), "=r"(a1)
                    : "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call (uintptr_t arg0)
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a1 __asm__ ("a1");
  __extension__ register uintptr_t a0 __asm__ ("a0") = arg0;
  __asm__ volatile ("ecall\n"
                    : "+r"(a0), "=r"(a1)
                    : "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call (uintptr_t arg0, uintptr_t arg1)
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a1 __asm__ ("a1") = arg1;
  __extension__ register uintptr_t a0 __asm__ ("a0") = arg0;
  __asm__ volatile ("ecall\n"
                    : "+r"(a0), "+r"(a1)
                    : "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call (uintptr_t arg0, uintptr_t arg1, uintptr_t arg2)
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a2 __asm__ ("a2") = arg2;
  __extension__ register uintptr_t a1 __asm__ ("a1") = arg1;
  __extension__ register uintptr_t a0 __asm__ ("a0") = arg0;
  __asm__ volatile ("ecall\n"
                    : "+r"(a0), "+r"(a1)
                    : "r"(a2), "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call (uintptr_t arg0, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3)
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a3 __asm__ ("a3") = arg3;
  __extension__ register uintptr_t a2 __asm__ ("a2") = arg2;
  __extension__ register uintptr_t a1 __asm__ ("a1") = arg1;
  __extension__ register uintptr_t a0 __asm__ ("a0") = arg0;
  __asm__ volatile ("ecall\n"
                    : "+r"(a0), "+r"(a1)
                    : "r"(a2), "r"(a3), "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call (uintptr_t arg0, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3,
          uintptr_t arg4)
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a4 __asm__ ("a4") = arg4;
  __extension__ register uintptr_t a3 __asm__ ("a3") = arg3;
  __extension__ register uintptr_t a2 __asm__ ("a2") = arg2;
  __extension__ register uintptr_t a1 __asm__ ("a1") = arg1;
  __extension__ register uintptr_t a0 __asm__ ("a0") = arg0;
  __asm__ volatile ("ecall\n"
                    : "+r"(a0), "+r"(a1)
                    : "r"(a2), "r"(a3), "r"(a4), "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

template <riscv_sbi_eid Eid, auto Fid>
inline riscv_sbi_ret
sbi_call (uintptr_t arg0, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3,
          uintptr_t arg4, uintptr_t arg5)
{
  __extension__ register uintptr_t a7 __asm__ ("a7")
      = static_cast<uintptr_t> (Eid);
  __extension__ register uintptr_t a6 __asm__ ("a6")
      = static_cast<uintptr_t> (Fid);
  __extension__ register uintptr_t a5 __asm__ ("a5") = arg5;
  __extension__ register uintptr_t a4 __asm__ ("a4") = arg4;
  __extension__ register uintptr_t a3 __asm__ ("a3") = arg3;
  __extension__ register uintptr_t a2 __asm__ ("a2") = arg2;
  __extension__ register uintptr_t a1 __asm__ ("a1") = arg1;
  __extension__ register uintptr_t a0 __asm__ ("a0") = arg0;
  __asm__ volatile ("ecall\n"
                    : "+r"(a0), "+r"(a1)
                    : "r"(a2), "r"(a3), "r"(a4), "r"(a5), "r"(a6), "r"(a7)
                    : "memory");
  return riscv_sbi_ret{ .error = static_cast<riscv_sbi_error> (a0),
                        .value = static_cast<intptr_t> (a1) };
}

namespace riscv_sbi
{

// Base Extension calls

inline riscv_sbi_ret
get_spec_version ()
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::GET_SPEC_VERSION> ();
}

inline riscv_sbi_ret
get_impl_id ()
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::GET_IMPL_ID> ();
}

inline riscv_sbi_ret
get_impl_version ()
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::GET_IMPL_VERSION> ();
}

inline riscv_sbi_ret
probe_extension (riscv_sbi_eid eid)
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::PROBE_EXTENSION> (
      static_cast<uintptr_t> (eid));
}

inline riscv_sbi_ret
get_mvendorid ()
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::GET_MVENDORID> ();
}

inline riscv_sbi_ret
get_marchid ()
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::GET_MARCHID> ();
}

inline riscv_sbi_ret
get_mimpid ()
{
  return sbi_call<riscv_sbi_eid::BASE, riscv_sbi_base::GET_MIMPID> ();
}

// Timer Extension calls

inline riscv_sbi_ret
set_timer (uint64_t time)
{
  return sbi_call<riscv_sbi_eid::TIMER, riscv_sbi_timer::SET_TIMER> (time);
}

// IPI Extension calls

inline riscv_sbi_ret
send_ipi (hart_mask hart_mask, hart_mask_base hart_mask_base)
{
  return sbi_call<riscv_sbi_eid::IPI, riscv_sbi_ipi::SEND_IPI> (
      hart_mask, hart_mask_base);
}

// System Reset Extension calls

inline riscv_sbi_ret
system_reset (riscv_sbi_reset_type reset_type,
              riscv_sbi_reset_reason reset_reason)
{
  return sbi_call<riscv_sbi_eid::SYSTEM_RESET,
                  riscv_sbi_system_reset::SYSTEM_RESET> (
      static_cast<uint32_t> (reset_type),
      static_cast<uint32_t> (reset_reason));
}

// Remote fence Extension calls

inline riscv_sbi_ret
remote_fence_i (hart_mask hart_mask, hart_mask_base hart_mask_base)
{
  return sbi_call<riscv_sbi_eid::RFENCE, riscv_sbi_rfence::FENCE_I> (
      hart_mask, hart_mask_base);
}

inline riscv_sbi_ret
remote_sfence_vma (hart_mask hart_mask, hart_mask_base hart_mask_base,
                   uintptr_t start_addr, uintptr_t size)
{
  return sbi_call<riscv_sbi_eid::RFENCE, riscv_sbi_rfence::SFENCE_VMA> (
      hart_mask, hart_mask_base, start_addr, size);
}

inline riscv_sbi_ret
remote_sfence_vma_asid (hart_mask hart_mask, hart_mask_base hart_mask_base,
                        uintptr_t start_addr, uintptr_t size, uint64_t asid)
{
  return sbi_call<riscv_sbi_eid::RFENCE, riscv_sbi_rfence::SFENCE_VMA_ASID> (
      hart_mask, hart_mask_base, start_addr, size, asid);
}

// Hart State Management Extension calls

inline riscv_sbi_ret
hart_start (hart_id hart_id, uintptr_t start_addr, uint64_t opaque)
{
  return sbi_call<riscv_sbi_eid::HART, riscv_sbi_hart::START> (
      hart_id, start_addr, opaque);
}

inline riscv_sbi_ret
hart_stop ()
{
  return sbi_call<riscv_sbi_eid::HART, riscv_sbi_hart::STOP> ();
}

inline riscv_sbi_ret
hart_get_status (hart_id hart_id)
{
  return sbi_call<riscv_sbi_eid::HART, riscv_sbi_hart::GET_STATUS> (hart_id);
}

inline riscv_sbi_ret
hart_suspend (hart_id hart_id, uintptr_t resume_addr, uint64_t opaque)
{
  return sbi_call<riscv_sbi_eid::HART, riscv_sbi_hart::SUSPEND> (
      hart_id, resume_addr, opaque);
}

// Debug Console Extension calls

inline riscv_sbi_ret
debug_console_write (uintptr_t num_bytes, uintptr_t base_addr_lo,
                     uintptr_t base_addr_hi)
{
  return sbi_call<riscv_sbi_eid::DBCN, riscv_sbi_dbcn::WRITE> (
      num_bytes, base_addr_lo, base_addr_hi);
}

inline riscv_sbi_ret
debug_console_read (uintptr_t num_bytes, uintptr_t base_addr_lo,
                    uintptr_t base_addr_hi)
{
  return sbi_call<riscv_sbi_eid::DBCN, riscv_sbi_dbcn::READ> (
      num_bytes, base_addr_lo, base_addr_hi);
}

inline riscv_sbi_ret
debug_console_write_byte (uint8_t byte)
{
  return sbi_call<riscv_sbi_eid::DBCN, riscv_sbi_dbcn::WRITE_BYTE> (byte);
}

} // namespace riscv_sbi

} // namespace arch

#endif // LIB_ARCH_RISCV64_TARGET_RISCV64_SBI_CALL_H
