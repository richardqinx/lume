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
 * Adapted from Fuchsia Zircon's arch/riscv64/sbi.h (MIT license).
 */
// RISC-V Supervisor Binary Interface (SBI) kernel wrapper API.

#ifndef ARCH_RISCV_SBI_H
#define ARCH_RISCV_SBI_H

#include <stdint.h>

#include <lib/arch/riscv64/sbi-call.h>
#include <lib/arch/riscv64/sbi.h>
#include <lume/result.h>
#include <lume/status.h>

enum class sbi_extension : uint8_t
{
  BASE = 0,
  TIMER = 1,
  IPI = 2,
  RFENCE = 3,
  HART = 4,
  SYSTEM_RESET = 5,
  PMU = 6,
  DBCN = 7,
  SUSP = 8,
  CPPC = 9,
};

// Probe supported SBI extensions (callable very early on BSP).
void riscv_sbi_early_init () noexcept;

// Log SBI version, firmware IDs, and probed extensions via klog.
void riscv_sbi_init () noexcept;

// Returns true if the given SBI extension was detected during early init.
[[nodiscard]] bool riscv_sbi_has_extension (sbi_extension ext) noexcept;

// Translates an SBI error code to a Lume status code.
[[nodiscard]] lx_status_t
riscv_sbi_status_to_lx_status (arch::riscv_sbi_error error) noexcept;

inline lx_status_t
sbi_set_timer (uint64_t stime_value) noexcept
{
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::set_timer (stime_value).error);
}

[[nodiscard]] lx_status_t
sbi_send_ipi (arch::hart_mask mask, arch::hart_mask_base mask_base) noexcept;
[[nodiscard]] lx_status_t sbi_hart_start (arch::hart_id hart_id,
                                          uintptr_t start_addr,
                                          uint64_t opaque) noexcept;
[[nodiscard]] lx_status_t sbi_hart_stop () noexcept;
[[nodiscard]] lx::result<arch::riscv_sbi_hart_state>
sbi_hart_get_status (arch::hart_id hart_id) noexcept;

[[nodiscard]] lx_status_t
sbi_remote_fence_i (arch::hart_mask mask,
                    arch::hart_mask_base mask_base) noexcept;
[[nodiscard]] lx_status_t
sbi_remote_sfence_vma (arch::hart_mask mask, arch::hart_mask_base mask_base,
                       uintptr_t start, uintptr_t size) noexcept;
[[nodiscard]] lx_status_t
sbi_remote_sfence_vma_asid (arch::hart_mask mask,
                            arch::hart_mask_base mask_base, uintptr_t start,
                            uintptr_t size, uint64_t asid) noexcept;

[[nodiscard]] lx_status_t sbi_debug_console_write_byte (uint8_t byte) noexcept;

[[nodiscard]] lx_status_t sbi_shutdown () noexcept;
[[nodiscard]] lx_status_t sbi_reset () noexcept;

#endif // ARCH_RISCV_SBI_H
