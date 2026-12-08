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
// RISC-V 64-bit CPU-private architectural state embedded in cpu_local Zone 2.

#ifndef ARCH_RISCV_CPU_STATE_H
#define ARCH_RISCV_CPU_STATE_H

#include <stdint.h>

// Strictly CPU-private fields; remote CPUs must look up hardware hart IDs via
// a separate read-only arch table rather than touching Zone 2.
struct arch_cpu_state
{
  uintptr_t kernel_sp = 0;
  uintptr_t trap_scratch = 0;
  uintptr_t irq_stack_top = 0;
  uint64_t hart_id = 0;
};
static_assert (sizeof (arch_cpu_state) == 32);

#endif // ARCH_RISCV_CPU_STATE_H
