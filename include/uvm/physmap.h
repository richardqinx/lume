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

// MI direct-map interface supplied by the selected target or host backend.

#ifndef UVM_PHYSMAP_H
#define UVM_PHYSMAP_H

// arch_physmap_init installs an already-established map before bootstrap.
// phys_to_virt and virt_to_phys are context-free translations for mapped RAM;
// callers supply valid addresses, with invalid translations asserting.

#include <arch/physmap.h>

#endif // UVM_PHYSMAP_H
