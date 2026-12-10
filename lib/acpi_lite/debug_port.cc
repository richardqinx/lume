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
 * Adapted from Fuchsia Zircon's acpi_lite/debug_port.cc (MIT license).
 */
// ACPI DBG2 debug serial port parser implementation.

#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/debug_port.h>
#include <lib/acpi_lite/structures.h>
#include <lume/result.h>
#include <stddef.h>
#include <stdint.h>

#include "binary_reader.h"

namespace acpi_lite
{

lx::result<acpi_debug_port_descriptor>
parse_acpi_dbg2_table (const acpi_dbg2_table &debug_table)
{
  // Ensure there is at least one debug port.
  if (debug_table.num_entries < 1)
    {
      return lx::error_result (LX_ERR_NOT_FOUND);
    }

  // read the first device by seeking to |offset| and reading an
  // acpi_dbg2_device.
  binary_reader reader
      = binary_reader::from_variable_sized_struct (&debug_table);
  if (!reader.skip_bytes (debug_table.offset))
    {
      return lx::error_result (LX_ERR_INTERNAL);
    }
  const acpi_dbg2_device *device = reader.read<acpi_dbg2_device> ();
  if (device == nullptr)
    {
      return lx::error_result (LX_ERR_INTERNAL);
    }

  // Ensure we are a supported type.
  if (device->port_type != ACPI_DBG2_TYPE_SERIAL_PORT
      || device->port_subtype != ACPI_DBG2_SUBTYPE_16550_COMPATIBLE)
    {
      return lx::error_result (LX_ERR_NOT_SUPPORTED);
    }

  // We need at least one register.
  if (device->register_count < 1)
    {
      return lx::error_result (LX_ERR_NOT_SUPPORTED);
    }

  // Get base address.
  reader = binary_reader::from_variable_sized_struct (device);
  if (!reader.skip_bytes (device->base_address_offset))
    {
      return lx::error_result (LX_ERR_INTERNAL);
    }
  const acpi_generic_address *address
      = reader.read_fixed_length<acpi_generic_address> ();
  if (address == nullptr)
    {
      return lx::error_result (LX_ERR_INTERNAL);
    }

  // Get length.
  reader = binary_reader::from_variable_sized_struct (device);
  if (!reader.skip_bytes (device->address_size_offset))
    {
      return lx::error_result (LX_ERR_INTERNAL);
    }
  const auto *length = reader.read_fixed_length<packed_value<uint32_t>> ();
  if (length == nullptr)
    {
      return lx::error_result (LX_ERR_INTERNAL);
    }

  acpi_debug_port_descriptor result = {
    .type = acpi_debug_port_descriptor::port_type::MMIO,
    .address = static_cast<uintptr_t> (address->address),
    .length = length->value,
  };
  switch (address->address_space_id)
    {
    case ACPI_ADDR_SPACE_MEMORY:
      result.type = acpi_debug_port_descriptor::port_type::MMIO;
      break;
    case ACPI_ADDR_SPACE_IO:
      result.type = acpi_debug_port_descriptor::port_type::PIO;
      break;
    default:
      return lx::error_result (LX_ERR_NOT_SUPPORTED);
    }
  return lx::ok (result);
}

lx::result<acpi_debug_port_descriptor>
get_debug_port (const acpi_parser_interface &parser)
{
  // Find the DBG2 table entry.
  const acpi_dbg2_table *debug_table
      = get_table_by_type<acpi_dbg2_table> (parser);
  if (debug_table == nullptr)
    {
      return lx::error_result (LX_ERR_NOT_FOUND);
    }
  return parse_acpi_dbg2_table (*debug_table);
}

} // namespace acpi_lite
