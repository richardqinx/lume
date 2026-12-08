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
// Host validation backend (arch_host) CPU-private state for Zone 2.

#ifndef ARCH_HOST_CPU_STATE_H
#define ARCH_HOST_CPU_STATE_H

#include <stdint.h>

// Strictly local to the simulated CPU pthread; NEVER accessed by remote CPUs.
struct arch_cpu_state
{
  bool irqs_disabled = true;
  uintptr_t pthread_tag = 0;
};
static_assert (sizeof (arch_cpu_state) <= 16);

#endif // ARCH_HOST_CPU_STATE_H
