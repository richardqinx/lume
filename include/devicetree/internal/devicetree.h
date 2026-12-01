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
// Internal big-endian cell parsing helpers for devicetree.
// Adapted from Zircon's lib/devicetree/internal/devicetree.h.

#ifndef DEVICETREE_INTERNAL_DEVICETREE_H
#define DEVICETREE_INTERNAL_DEVICETREE_H

#include <inttypes.h>
#include <ktl/span.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace devicetree
{
namespace internal
{

using byte_view = ktl::span<const uint8_t>;

struct read_big_endian_u32_result
{
  uint32_t value;
  byte_view tail;
};

[[nodiscard]] constexpr read_big_endian_u32_result
read_big_endian_u32 (byte_view bytes)
{
  LX_ASSERT (bytes.size () >= sizeof (uint32_t));
  return {
    (static_cast<uint32_t> (bytes[0]) << 24)
        | (static_cast<uint32_t> (bytes[1]) << 16)
        | (static_cast<uint32_t> (bytes[2]) << 8)
        | static_cast<uint32_t> (bytes[3]),
    bytes.subspan (sizeof (uint32_t)),
  };
}

template <size_t N>
[[nodiscard]] constexpr uint64_t
parse_cells (byte_view bytes)
{
  static_assert (N == 1 || N == 2, "Only 1 or 2 cells are supported");
  const uint64_t higher = read_big_endian_u32 (bytes).value;
  if constexpr (N == 1)
    {
      return higher;
    }
  else
    {
      const uint64_t lower = read_big_endian_u32 (bytes.subspan (4)).value;
      return (higher << 32) | lower;
    }
}

[[nodiscard]] constexpr uint64_t
parse_cells (byte_view bytes, uint32_t num_cells)
{
  switch (num_cells)
    {
    case 1:
      return parse_cells<1> (bytes);
    case 2:
      return parse_cells<2> (bytes);
    default:
      LX_PANIC ("Invalid number of devicetree cells (%" PRIu32 ")", num_cells);
    }
}

} // namespace internal
} // namespace devicetree

#endif // DEVICETREE_INTERNAL_DEVICETREE_H
