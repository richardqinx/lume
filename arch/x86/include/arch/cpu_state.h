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
// x86-64 CPU-private architectural state embedded in cpu_local Zone 2.

#ifndef ARCH_X86_CPU_STATE_H
#define ARCH_X86_CPU_STATE_H

#include <stdint.h>

struct cpu_local;
struct x86_tss;

// Hot x86-64 fields accessed via %gs-relative single-instruction loads/stores.
// Remote CPUs look up APIC IDs via a separate read-only arch table; bulky
// structures (TSS, IST stacks) live outside Zone 2 behind pointers.
struct arch_cpu_state
{
  cpu_local *self = nullptr;
  uintptr_t kernel_sp = 0;
  uintptr_t user_sp_scratch = 0;
  uintptr_t stack_guard = 0;
  x86_tss *tss = nullptr;
};
static_assert (sizeof (arch_cpu_state) == 40);

#endif // ARCH_X86_CPU_STATE_H
