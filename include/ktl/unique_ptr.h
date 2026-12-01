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
// Curated freestanding std::unique_ptr re-export for the Lume kernel.

#ifndef KTL_UNIQUE_PTR_H
#define KTL_UNIQUE_PTR_H

#include <memory>

namespace ktl
{

using std::default_delete;
using std::unique_ptr;

} // namespace ktl

#endif // KTL_UNIQUE_PTR_H
