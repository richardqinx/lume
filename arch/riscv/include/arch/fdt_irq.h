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
// RISC-V64 FDT interrupt controller discovery (AIA IMSIC + APLIC and PLIC)
// built on lib/devicetree.

#ifndef ARCH_RISCV_FDT_IRQ_H
#define ARCH_RISCV_FDT_IRQ_H

#include <stdint.h>

#include <arch/aia.h>
#include <kbl/inline_function.h>
#include <ktl/array.h>
#include <lib/devicetree/devicetree.h>
#include <lume/cpu_set.h>
#include <lume/result.h>
#include <lume/status.h>

struct riscv_fdt_cpu_info
{
  uint64_t hart_id = 0;
  uint32_t intc_phandle = 0;
  bool valid = false;
};

struct riscv_fdt_plic_info
{
  bool present = false;
  uint64_t mmio_paddr = 0;
  uint64_t mmio_size = 0;
  uint32_t num_sources = 0;
  ktl::array<uint32_t, MAX_CPUS> cpu_s_contexts{};
  ktl::array<bool, MAX_CPUS> cpu_s_context_valid{};
};

struct riscv_fdt_imsic_info
{
  bool present = false;
  uint32_t phandle = 0;
  uint32_t num_ids = 0;
  uint32_t guest_index_bits = 0;
  ktl::array<uint64_t, MAX_CPUS> cpu_file_paddr{};
  ktl::array<uint32_t, MAX_CPUS> cpu_hart_index{};
  ktl::array<bool, MAX_CPUS> cpu_file_valid{};
};

struct riscv_fdt_aplic_info
{
  bool present = false;
  uint64_t mmio_paddr = 0;
  uint64_t mmio_size = 0;
  uint32_t num_sources = 0;
  aplic_delivery_mode mode = aplic_delivery_mode::DIRECT;
  uint32_t msi_parent_phandle = 0;
  ktl::array<uint32_t, MAX_CPUS> cpu_idc{};
  ktl::array<bool, MAX_CPUS> cpu_idc_valid{};
};

struct riscv_fdt_irq_info
{
  ktl::array<riscv_fdt_cpu_info, MAX_CPUS> cpus{};
  uint32_t cpu_count = 0;
  riscv_fdt_plic_info plic{};
  riscv_fdt_imsic_info imsic{};
  riscv_fdt_aplic_info aplic{};
};

// Pure FDT interrupt topology parser (safe to unit test offline on host).
[[nodiscard]] lx::result<riscv_fdt_irq_info>
riscv_fdt_parse_irqs (const devicetree::devicetree &dt) noexcept;

// Parses FDT interrupt topology, registers CPU hart IDs, and brings up the
// preferred S-mode interrupt controller hierarchy (AIA IMSIC+APLIC > AIA
// APLIC-Direct > PLIC).
[[nodiscard]] lx_status_t
riscv_fdt_init_irqs (const devicetree::devicetree &dt,
                     kbl::inline_function<uintptr_t (uint64_t)> phys_to_virt,
                     uint32_t base_global_irq) noexcept;

#endif // ARCH_RISCV_FDT_IRQ_H
