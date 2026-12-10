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

// FDT RAM, fixed reservations, and NUMA affinity for PMM bootstrap.

#ifndef ARCH_RISCV_FDT_MEM_H
#define ARCH_RISCV_FDT_MEM_H

#include <lib/devicetree/devicetree.h>
#include <uvm/pmm.h>

// Single-CPU boot collector for memory nodes, memreserve, and reserved-memory.
// Returns malformed/range/capacity errors, or NOT_SUPPORTED for dynamic
// reserved-memory allocation. On error, discard the partially collected map.
[[nodiscard]] lx_status_t
riscv_fdt_discover_memory (const devicetree::devicetree &dt,
                           pmm_boot_map &map) noexcept;

#endif // ARCH_RISCV_FDT_MEM_H
