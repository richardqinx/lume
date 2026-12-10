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
 * Adapted from Fuchsia Zircon's acpi_lite/debug_port.h (MIT license).
 */
// ACPI DBG2 debug serial port discovery.

#ifndef ACPI_LITE_DEBUG_PORT_H
#define ACPI_LITE_DEBUG_PORT_H

#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/structures.h>
#include <lume/result.h>
#include <stddef.h>
#include <stdint.h>

namespace acpi_lite
{

// Describes a dedicated system debug port suitable for low-level debugging and
// diagnostics.
//
// Currently, we only support a 16550-compatible UART using MMIO or PIO.
struct acpi_debug_port_descriptor
{
  enum class port_type
  {
    MMIO,
    PIO,
  };

  port_type type;
  // Physical MMIO base for MMIO, or the first I/O port for PIO.
  uintptr_t address;
  size_t length;
};

// Discovers a 16550-compatible debug serial port from the ACPI DBG2 table.
lx::result<acpi_debug_port_descriptor>
get_debug_port (const acpi_parser_interface &parser);

// Parse a supplied DBG2 table, reporting unsupported or malformed devices as
// errors rather than returning a partially initialized descriptor.
lx::result<acpi_debug_port_descriptor>
parse_acpi_dbg2_table (const acpi_dbg2_table &debug_table);

} // namespace acpi_lite

#endif // ACPI_LITE_DEBUG_PORT_H
