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
 * Adapted from Fuchsia Zircon's acpi_lite/acpi_lite.cc (MIT license).
 */
// Static ACPI RSDP/RSDT/XSDT parser implementation.

#include <lib/acpi_lite/acpi_lite.h>
#include <inttypes.h>
#include <lume/assert.h>
#include <lib/pretty/hexdump.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace acpi_lite
{
namespace
{

// Map a variable-length structure into memory.
//
// Perform a two-phase phys_to_ptr conversion:
//
//   1. We first read a fixed-sized header.
//   2. We next determine the length of the structure by reading the fields.
//   3. We finally map in the full size of the structure.
//
// This allows us to handle the common use-case where the number of bytes that
// need to be accessed at a particular address cannot be determined until we
// first read a header at that address.
template <typename T>
lx::result<const T *>
map_structure (phys_mem_reader &reader, uintptr_t phys)
{
  lx::result<const void *> result = reader.phys_to_ptr (phys, sizeof (T));
  if (result.is_error ())
    {
      return result.take_error ();
    }
  const auto *header = static_cast<const T *> (result.value ());
  // Ensure that the length looks reasonable.
  if (header->size () < sizeof (T))
    {
      return lx::error_result (LX_ERR_IO_DATA_INTEGRITY);
    }

  // Get the number of bytes the full structure needs, as determined by its
  // header.
  result = reader.phys_to_ptr (phys, header->size ());
  if (result.is_error ())
    {
      return result.take_error ();
    }
  return lx::ok (static_cast<const T *> (result.value ()));
}

bool
validate_rsdp (const acpi_rsdp *rsdp) noexcept
{
  // Verify the rsdp signature.
  if (rsdp->sig1 != acpi_rsdp::SIGNATURE1
      || rsdp->sig2 != acpi_rsdp::SIGNATURE2)
    {
      return false;
    }
  return acpi_checksum_valid (rsdp, sizeof (acpi_rsdp));
}

struct root_system_table_details
{
  uint64_t rsdp_address;
  uint32_t rsdt_address;
  uint64_t xsdt_address;
};

lx::result<root_system_table_details>
parse_rsdp (phys_mem_reader &reader, uintptr_t rsdp_pa)
{
  lx::result<const void *> maybe_rsdp_v1
      = reader.phys_to_ptr (rsdp_pa, sizeof (acpi_rsdp));
  if (maybe_rsdp_v1.is_error ())
    {
      return maybe_rsdp_v1.take_error ();
    }
  const auto *rsdp_v1
      = static_cast<const acpi_rsdp *> (maybe_rsdp_v1.value ());
  // Verify the v1 header details.
  if (!validate_rsdp (rsdp_v1))
    {
      return lx::error_result (LX_ERR_NOT_FOUND);
    }

  // if this is just a v1 rsdp, parse it and finish up.
  if (rsdp_v1->revision < 2)
    {
      return lx::ok (root_system_table_details{
          .rsdp_address = rsdp_pa,
          .rsdt_address = rsdp_v1->rsdt_address,
          .xsdt_address = 0,
      });
    }

  lx::result<const acpi_rsdp_v2 *> rsdp_v2
      = map_structure<acpi_rsdp_v2> (reader, rsdp_pa);
  if (rsdp_v2.is_error ())
    {
      return rsdp_v2.take_error ();
    }
  // Validate the checksum of the larger structure.
  if (!acpi_checksum_valid (rsdp_v2.value (), rsdp_v2.value ()->length))
    {
      return lx::error_result (LX_ERR_NOT_FOUND);
    }

  return lx::ok (root_system_table_details{
      .rsdp_address = rsdp_pa,
      .rsdt_address = rsdp_v2.value ()->v1.rsdt_address,
      .xsdt_address = rsdp_v2.value ()->xsdt_address,
  });
}

#if defined(__x86_64__)
lx::result<uintptr_t>
find_rsdp_pc (phys_mem_reader &reader)
{
  lx::result<const void *> maybe_bios_section = reader.phys_to_ptr (
      BIOS_READ_ONLY_AREA_START, BIOS_READ_ONLY_AREA_LENGTH);
  if (maybe_bios_section.is_error ())
    {
      return maybe_bios_section.take_error ();
    }
  const auto *bios_section
      = static_cast<const uint8_t *> (maybe_bios_section.value ());

  // Try each 16-byte boundary in the BIOS area [0xe0000, 0xfffff] while enough
  // bytes remain for an acpi_rsdp header.
  for (size_t offset = 0;
       offset <= BIOS_READ_ONLY_AREA_LENGTH - sizeof (acpi_rsdp); offset += 16)
    {
      const auto *rsdp
          = reinterpret_cast<const acpi_rsdp *> (bios_section + offset);
      if (validate_rsdp (rsdp))
        {
          return lx::ok (BIOS_READ_ONLY_AREA_START + offset);
        }
    }
  return lx::error_result (LX_ERR_NOT_FOUND);
}
#endif

lx::result<root_system_table_details>
find_root_tables (phys_mem_reader &physmem_reader, uintptr_t rsdp_pa)
{
  // if the user gave us an explicit rsdp, just use that directly.
  if (rsdp_pa != 0)
    {
      return parse_rsdp (physmem_reader, rsdp_pa);
    }

#if defined(__x86_64__)
  {
    lx::result<uintptr_t> result = find_rsdp_pc (physmem_reader);
    if (result.is_ok ())
      {
        return parse_rsdp (physmem_reader, result.value ());
      }
  }
#endif

  return lx::error_result (LX_ERR_NOT_FOUND);
}

} // namespace

uint8_t
acpi_checksum (const void *raw_buf, size_t len) noexcept
{
  uint8_t c = 0;
  const auto *buf = static_cast<const uint8_t *> (raw_buf);
  for (size_t i = 0; i < len; ++i)
    {
      c = static_cast<uint8_t> (c + buf[i]);
    }
  // The checksum is valid if the sum of bytes mod 256 == 0.
  //
  // We return "-c" here. This doesn't change a valid checksum, and allows code
  // calculating checksums to use to code:
  //
  //   foo.checksum = acpi_checksum(&foo, sizeof(foo));
  //
  return static_cast<uint8_t> (-c);
}

bool
acpi_checksum_valid (const void *buf, size_t len) noexcept
{
  return acpi_checksum (buf, len) == 0;
}

lx::result<const acpi_rsdt *>
validate_rsdt (phys_mem_reader &reader, uint32_t rsdt_pa, size_t *num_tables)
{
  lx::result<const acpi_rsdt *> rsdt
      = map_structure<acpi_rsdt> (reader, rsdt_pa);
  if (rsdt.is_error ())
    {
      return rsdt.take_error ();
    }
  // Ensure we have an RSDT signature.
  if (rsdt.value ()->header.sig != acpi_rsdt::SIGNATURE)
    {
      return lx::error_result (LX_ERR_NOT_FOUND);
    }
  // Validate checksum.
  if (!acpi_checksum_valid (rsdt.value (), rsdt.value ()->header.length))
    {
      return lx::error_result (LX_ERR_IO_DATA_INTEGRITY);
    }
  // Ensure this is a revision we understand.
  if (rsdt.value ()->header.revision != 1)
    {
      return lx::error_result (LX_ERR_NOT_SUPPORTED);
    }

  // Compute the number of tables we have.
  *num_tables = (rsdt.value ()->header.length - sizeof (acpi_sdt_header))
                / sizeof (uint32_t);
  return rsdt;
}

lx::result<const acpi_xsdt *>
validate_xsdt (phys_mem_reader &reader, uint64_t xsdt_pa, size_t *num_tables)
{
  lx::result<const acpi_xsdt *> xsdt
      = map_structure<acpi_xsdt> (reader, static_cast<uintptr_t> (xsdt_pa));
  if (xsdt.is_error ())
    {
      return xsdt.take_error ();
    }
  // Ensure we have an XSDT signature.
  if (xsdt.value ()->header.sig != acpi_xsdt::SIGNATURE)
    {
      return lx::error_result (LX_ERR_NOT_FOUND);
    }
  // Validate checksum.
  if (!acpi_checksum_valid (xsdt.value (), xsdt.value ()->header.length))
    {
      return lx::error_result (LX_ERR_IO_DATA_INTEGRITY);
    }
  // Ensure this is a revision we understand.
  if (xsdt.value ()->header.revision != 1)
    {
      return lx::error_result (LX_ERR_NOT_SUPPORTED);
    }

  // Compute the number of tables we have.
  *num_tables = (xsdt.value ()->header.length - sizeof (acpi_sdt_header))
                / sizeof (uint64_t);
  return xsdt;
}

uintptr_t
acpi_parser::get_table_phys_addr (size_t index) const
{
  if (index >= m_num_tables)
    {
      return 0;
    }
  // Get the physical address for the index'th table.
  return m_xsdt != nullptr ? static_cast<uintptr_t> (m_xsdt->addr64 (index))
                           : static_cast<uintptr_t> (m_rsdt->addr32 (index));
}

const acpi_sdt_header *
acpi_parser::get_table_at_index (size_t index) const
{
  uintptr_t paddr = get_table_phys_addr (index);
  if (paddr == 0)
    {
      return nullptr;
    }
  // Map it in.
  return map_structure<acpi_sdt_header> (*m_reader, paddr).value_or (nullptr);
}

const acpi_sdt_header *
get_table_by_signature (const acpi_parser_interface &parser,
                        acpi_signature sig)
{
  size_t num_tables = parser.num_tables ();
  for (size_t i = 0; i < num_tables; ++i)
    {
      const acpi_sdt_header *header = parser.get_table_at_index (i);
      if (header == nullptr)
        {
          continue;
        }
      // continue searching if the header doesn't match.
      if (sig != header->sig)
        {
          continue;
        }
      // if the checksum is invalid, keep searching.
      if (!acpi_checksum_valid (header, header->length))
        {
          continue;
        }
      return header;
    }
  return nullptr;
}

lx::result<acpi_parser>
acpi_parser::init (phys_mem_reader &physmem_reader, uintptr_t rsdp_pa)
{
  lx::result<root_system_table_details> root_tables
      = find_root_tables (physmem_reader, rsdp_pa);
  if (root_tables.is_error ())
    {
      return root_tables.take_error ();
    }

  // if an XSDT table exists, try using it first.
  if (root_tables.value ().xsdt_address != 0)
    {
      size_t num_tables = 0;
      lx::result<const acpi_xsdt *> xsdt = validate_xsdt (
          physmem_reader, root_tables.value ().xsdt_address, &num_tables);
      if (xsdt.is_ok ())
        {
          return lx::ok (acpi_parser (
              physmem_reader,
              static_cast<uintptr_t> (root_tables.value ().rsdp_address),
              nullptr, xsdt.value (), num_tables,
              static_cast<uintptr_t> (root_tables.value ().xsdt_address)));
        }
    }

  // Otherwise, try using the RSDT.
  if (root_tables.value ().rsdt_address != 0)
    {
      size_t num_tables = 0;
      lx::result<const acpi_rsdt *> rsdt = validate_rsdt (
          physmem_reader, root_tables.value ().rsdt_address, &num_tables);
      if (rsdt.is_ok ())
        {
          return lx::ok (acpi_parser (
              physmem_reader,
              static_cast<uintptr_t> (root_tables.value ().rsdp_address),
              rsdt.value (), nullptr, num_tables,
              root_tables.value ().rsdt_address));
        }
    }

  return lx::error_result (LX_ERR_NOT_FOUND);
}

void
acpi_parser::dump_tables () const
{
  printf ("root table at paddr %#" PRIxPTR ":\n", m_root_table_addr);
  if (m_xsdt != nullptr)
    {
      hexdump (m_xsdt, m_xsdt->header.length);
    }
  else
    {
      LX_DEBUG_ASSERT (m_rsdt != nullptr);
      hexdump (m_rsdt, m_rsdt->header.length);
    }

  // walk the table list
  for (size_t i = 0; i < m_num_tables; ++i)
    {
      const acpi_sdt_header *header = get_table_at_index (i);
      if (header == nullptr)
        {
          continue;
        }
      char name[acpi_signature::ASCII_LENGTH + 1];
      header->sig.write_to_buffer (name);
      printf ("table %zu: '%s' at paddr %#" PRIxPTR ", len %" PRIu32 "\n", i,
              name, get_table_phys_addr (i), header->length);
      hexdump (header, header->length);
    }
}

} // namespace acpi_lite
