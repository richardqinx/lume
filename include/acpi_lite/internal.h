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
 * Adapted from Fuchsia Zircon's acpi_lite/internal.h (MIT license).
 */
// Internal endianness helpers for acpi_lite.

#ifndef ACPI_LITE_INTERNAL_H
#define ACPI_LITE_INTERNAL_H

#include <stdint.h>

namespace acpi_lite
{

#ifndef __BYTE_ORDER__
#error "Compiler does not provide __BYTE_ORDER__"
#endif

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
inline constexpr uint32_t
host_to_be32 (uint32_t x) noexcept
{
  return x;
}
#else
inline constexpr uint32_t
host_to_be32 (uint32_t x) noexcept
{
  return __builtin_bswap32 (x);
}
#endif

} // namespace acpi_lite

#endif // ACPI_LITE_INTERNAL_H
