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
// Curated freestanding <new> re-exports for the Lume kernel.

#ifndef KTL_NEW_H
#define KTL_NEW_H

#include <new>

namespace ktl
{

using std::align_val_t;
using std::destroying_delete;
using std::destroying_delete_t;
using std::launder;
using std::nothrow;
using std::nothrow_t;

} // namespace ktl

#endif // KTL_NEW_H
