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

// Host direct-map interface over disjoint mmap regions and MMIO holes.

#ifndef ARCH_HOST_PHYSMAP_H
#define ARCH_HOST_PHYSMAP_H

#include <uvm/types.h>

// Single-threaded alternative to multi-segment setup. Adopts a mapped buffer
// as physical [0, size); no host segments may already be installed.
void arch_physmap_init (uintptr_t base, size_t size) noexcept;

// Lockless translations after setup. Both require a mapped RAM address;
// MMIO holes and addresses outside the host mappings assert.
[[nodiscard]] void *phys_to_virt (paddr_t pa) noexcept;
[[nodiscard]] paddr_t virt_to_phys (const void *va) noexcept;

#endif // ARCH_HOST_PHYSMAP_H
