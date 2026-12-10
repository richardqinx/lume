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
// RISC-V Advanced Interrupt Architecture (AIA v1.0) IMSIC & APLIC driver APIs.

#ifndef ARCH_RISCV_AIA_H
#define ARCH_RISCV_AIA_H

#include <stdint.h>

#include <lume/cpu_set.h>
#include <lume/result.h>
#include <lume/status.h>

inline constexpr uint32_t AIA_IMSIC_IPI_EIID = 1;
inline constexpr uint32_t AIA_IMSIC_MIN_IDS = 63;
inline constexpr uint32_t AIA_IMSIC_MAX_IDS = 2047;
inline constexpr uint32_t AIA_APLIC_MAX_SOURCES = 1023;

enum class aplic_delivery_mode : uint8_t
{
  DIRECT = 0, // DM=0: per-hart IDC claim/complete delivery.
  MSI = 1,    // DM=1: forwards wired sources as MSIs to IMSIC.
};

// ---- IMSIC (AIA §3: Incoming Message-Signaled Interrupt Controller) ----

// Registers the FDT-discovered S-mode interrupt file (4 KiB page) and AIA hart
// index for logical `cpu_id`. Must be called before imsic_init () / init_cpu ().
void imsic_register_cpu_file (cpu_id_t cpu_id, uint32_t hart_index,
                              uintptr_t mmio_vaddr,
                              uint64_t mmio_paddr) noexcept;

// Initializes IMSIC with `num_ids` external interrupt identities (63..2047,
// `num_ids == 64*k - 1`), registers it as an irq_controller + MSI provider
// over [base_global_irq, base_global_irq + num_ids + 1), and installs
// imsic_handle_irq () as the RISC-V SEXT handler.
[[nodiscard]] lx_status_t imsic_init (uint32_t num_ids,
                                      uint32_t base_global_irq) noexcept;

// Returns true once IMSIC has been initialized and is active for SEXT + IPI.
[[nodiscard]] bool imsic_is_active () noexcept;

// Delivers a direct MMIO IPI (EIID 1) to `target_cpu` via its seteipnum_le
// interrupt file without trapping into M-mode SBI.
void imsic_send_ipi_cpu (cpu_id_t target_cpu) noexcept;

// Per-CPU IMSIC external interrupt handler invoked on S-mode SEXT.
void imsic_handle_irq () noexcept;

// Allocates a single IMSIC EIID bound to an external wired IRQ (`global_irq`,
// e.g. from APLIC DM=1), enabling it on `target_cpu` and returning the EIID.
[[nodiscard]] lx::result<uint32_t>
imsic_alloc_source_eiid (uint32_t global_irq, cpu_id_t target_cpu) noexcept;

// Releases an EIID previously allocated by imsic_alloc_source_eiid ().
void imsic_free_source_eiid (uint32_t eiid) noexcept;

// Moves an APLIC-bound EIID's enable bit from its previous hart to
// `new_target_cpu` and returns the new target's AIA hart index.
[[nodiscard]] lx::result<uint32_t>
imsic_retarget_source_eiid (uint32_t eiid, cpu_id_t new_target_cpu) noexcept;

// Queries the AIA hart index registered for `cpu_id` (used by APLIC DM=1).
[[nodiscard]] lx::result<uint32_t>
imsic_cpu_hart_index (cpu_id_t cpu_id) noexcept;

// ---- APLIC (AIA §4: Advanced Platform-Level Interrupt Controller) ----

// Registers the FDT-discovered APLIC IDC index for logical `cpu_id` (required
// for Direct delivery mode DM=0).
void aplic_register_cpu_idc (cpu_id_t cpu_id, uint32_t idc_index) noexcept;

// Initializes an APLIC S-mode domain mapped at `mmio_vaddr` (32 KiB) with
// `num_sources` wired sources (1..1023), registers it as an irq_controller over
// [base_global_irq, base_global_irq + num_sources + 1), and in DIRECT mode
// installs aplic_handle_irq () as the RISC-V SEXT handler.
[[nodiscard]] lx_status_t aplic_init (uintptr_t mmio_vaddr,
                                      uint32_t num_sources,
                                      uint32_t base_global_irq,
                                      aplic_delivery_mode mode) noexcept;

// Per-CPU APLIC Direct-mode (DM=0) external interrupt handler invoked on SEXT.
void aplic_handle_irq () noexcept;

#endif // ARCH_RISCV_AIA_H
