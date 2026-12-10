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
 * Adapted from Fuchsia Zircon's acpi_lite/apic.cc (MIT license).
 */
// ACPI MADT Local APIC, I/O APIC, and ISA interrupt override parser.

#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/apic.h>
#include <lib/acpi_lite/structures.h>
#include <lume/status.h>

#include "binary_reader.h"

namespace acpi_lite
{
namespace
{

template <typename T, typename F>
lx_status_t
for_each_madt_entry_of_type (const acpi_parser_interface &parser, uint8_t type,
                             const F &visitor)
{
  const acpi_madt_table *table = get_table_by_type<acpi_madt_table> (parser);
  if (table == nullptr)
    {
      return LX_ERR_NOT_FOUND;
    }

  binary_reader reader = binary_reader::from_payload_of_struct (table);
  while (!reader.empty ())
    {
      // read the header.
      //
      // if we get a short read (i.e., the reader isn't empty, but we can't read
      // a full header), then the table is corrupt.
      const acpi_sub_table_header *header
          = reader.read<acpi_sub_table_header> ();
      if (header == nullptr)
        {
          return LX_ERR_INTERNAL;
        }
      // if the type is incorrect, keep searching.
      if (header->type != type)
        {
          continue;
        }
      // Ensure the length is valid for an object of type T.
      if (header->length < sizeof (T))
        {
          return LX_ERR_INTERNAL;
        }
      lx_status_t status = visitor (reinterpret_cast<const T &> (*header));
      if (status != LX_OK)
        {
          return status;
        }
    }

  return LX_OK;
}

} // namespace

lx_status_t
enumerate_processor_local_apics (
    const acpi_parser_interface &parser,
    const kbl::inline_function<
        lx_status_t (const acpi_madt_local_apic_entry &)> &callback)
{
  return for_each_madt_entry_of_type<acpi_madt_local_apic_entry> (
      parser, ACPI_MADT_TYPE_LOCAL_APIC,
      [&callback] (const acpi_madt_local_apic_entry &record) -> lx_status_t
        {
          if ((record.flags & ACPI_MADT_FLAG_ENABLED) == 0)
            {
              return LX_OK;
            }
          return callback (record);
        });
}

lx_status_t
enumerate_io_apics (
    const acpi_parser_interface &parser,
    const kbl::inline_function<lx_status_t (const acpi_madt_io_apic_entry &)>
        &callback)
{
  return for_each_madt_entry_of_type<acpi_madt_io_apic_entry> (
      parser, ACPI_MADT_TYPE_IO_APIC, callback);
}

lx_status_t
enumerate_io_apic_isa_overrides (
    const acpi_parser_interface &parser,
    const kbl::inline_function<
        lx_status_t (const acpi_madt_int_source_override_entry &)> &callback)
{
  return for_each_madt_entry_of_type<acpi_madt_int_source_override_entry> (
      parser, ACPI_MADT_TYPE_INT_SOURCE_OVERRIDE, callback);
}

lx_status_t
enumerate_local_apic_addr_overrides (
    const acpi_parser_interface &parser,
    const kbl::inline_function<lx_status_t (
        const acpi_madt_local_apic_addr_override_entry &)> &callback)
{
  return for_each_madt_entry_of_type<
      acpi_madt_local_apic_addr_override_entry> (
      parser, ACPI_MADT_TYPE_LOCAL_APIC_ADDR_OVERRIDE, callback);
}

lx_status_t
enumerate_processor_local_x2apics (
    const acpi_parser_interface &parser,
    const kbl::inline_function<
        lx_status_t (const acpi_madt_local_x2apic_entry &)> &callback)
{
  return for_each_madt_entry_of_type<acpi_madt_local_x2apic_entry> (
      parser, ACPI_MADT_TYPE_LOCAL_X2APIC,
      [&callback] (const acpi_madt_local_x2apic_entry &record) -> lx_status_t
        {
          if ((record.flags & ACPI_MADT_FLAG_ENABLED) == 0)
            {
              return LX_OK;
            }
          return callback (record);
        });
}

} // namespace acpi_lite
