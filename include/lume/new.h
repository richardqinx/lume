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
// Freestanding placement new and delete operators for Lume.
//
// Delegates to <ktl/new.h> (vendored libstdc++ freestanding <new>) so
// placement new/delete never conflict regardless of header include order.
// Global allocating `operator new` has no definition in the kernel.

#ifndef LUME_NEW_H
#define LUME_NEW_H

#include <ktl/new.h>

#endif // LUME_NEW_H
