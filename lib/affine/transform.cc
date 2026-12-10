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
 * Adapted from Fuchsia Zircon's lib/affine/transform.cc (BSD-style license).
 */
// Implementation of affine::transform composition.

#include <lib/affine/transform.h>

namespace affine
{

transform
transform::compose (const transform &bc, const transform &ab,
                    exact exact_mode) noexcept
{
  // Anchor at A's origin, map its B coordinate into C, and multiply rates.
  // This implementation does not distribute a separate intermediate offset
  // between both origins as the upstream implementation does.
  return transform (
      ab.a_offset (), bc.apply (ab.b_offset ()),
      ratio::product (ab.get_ratio (), bc.get_ratio (), exact_mode));
}

} // namespace affine
