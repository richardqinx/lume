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
// RISC-V Platform-Level Interrupt Controller (PLIC) multi-CPU driver API.

#ifndef ARCH_RISCV_PLIC_H
#define ARCH_RISCV_PLIC_H

#include <stdint.h>

#include <lume/cpu_set.h>
#include <lume/status.h>

// Registers the FDT-discovered PLIC S-mode context ID for logical `cpu_id`.
// Must be called before plic_init_cpu () on that CPU.
void plic_register_cpu_context (cpu_id_t cpu_id,
                                uint32_t s_context_id) noexcept;

// Initializes the PLIC MMIO window (already mapped into kernel VA), registers
// it as an irq_controller over [base_global_irq, base_global_irq + num_irqs),
// and installs plic_handle_irq () as the RISC-V SEXT handler.
[[nodiscard]] lx_status_t plic_init (uintptr_t mmio_vaddr, uint32_t num_irqs,
                                     uint32_t base_global_irq) noexcept;

// Per-CPU PLIC external interrupt handler invoked on S-mode SEXT.
void plic_handle_irq () noexcept;

#endif // ARCH_RISCV_PLIC_H
