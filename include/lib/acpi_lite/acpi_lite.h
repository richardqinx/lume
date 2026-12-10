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
 * Adapted from Fuchsia Zircon's lib/acpi_lite.h (MIT license).
 */
// Allocation-free static ACPI table parser interface.

#ifndef ACPI_LITE_ACPI_LITE_H
#define ACPI_LITE_ACPI_LITE_H

#include <lib/acpi_lite/structures.h>
#include <lume/result.h>
#include <stddef.h>
#include <stdint.h>

namespace acpi_lite
{

// Translates physical addresses from ACPI tables into readable kernel
// pointers. Must outlive any acpi_parser constructed with it.
class phys_mem_reader
{
public:
  virtual ~phys_mem_reader () = default;
  virtual lx::result<const void *> phys_to_ptr (uintptr_t phys, size_t length)
      = 0;
};

// Abstract read-only interface over discovered ACPI System Description Tables.
class acpi_parser_interface
{
public:
  virtual ~acpi_parser_interface () = default;

  // Number of entries in the discovered root table.
  [[nodiscard]] virtual size_t num_tables () const = 0;
  // Return the indexed table, or nullptr if unavailable or out of range. A
  // non-null pointer covers at least header->length readable bytes.
  [[nodiscard]] virtual const acpi_sdt_header *
  get_table_at_index (size_t index) const = 0;
};

// Static ACPI table parser backed by an RSDP + XSDT/RSDT.
// Pass rsdp_pa = 0 on x86-64 to scan the legacy BIOS read-only area.
class acpi_parser final : public acpi_parser_interface
{
public:
  acpi_parser (const acpi_parser &) = default;
  acpi_parser &operator= (const acpi_parser &) = default;

  // Create a parser using caller-owned mappings. physmem_reader and mapped
  // table storage must outlive the returned parser. Propagate read errors;
  // return an error when no valid supported root table can be found.
  static lx::result<acpi_parser> init (phys_mem_reader &physmem_reader,
                                       uintptr_t rsdp_pa);

  [[nodiscard]] uint64_t
  rsdp_pa () const noexcept
  {
    return m_rsdp_addr;
  }

  // Print tables to debug output.
  void dump_tables () const;

  [[nodiscard]] size_t
  num_tables () const final
  {
    return m_num_tables;
  }

  [[nodiscard]] const acpi_sdt_header *
  get_table_at_index (size_t index) const final;

private:
  // Create a new acpi_parser.
  //
  // reader and the supplied rsdt/xsdt storage must outlive the instance.
  acpi_parser (phys_mem_reader &reader, uintptr_t rsdp_addr,
               const acpi_rsdt *rsdt, const acpi_xsdt *xsdt, size_t num_tables,
               uintptr_t root_table_addr) noexcept
      : m_reader (&reader), m_rsdt (rsdt), m_xsdt (xsdt),
        m_num_tables (num_tables), m_root_table_addr (root_table_addr),
        m_rsdp_addr (rsdp_addr)
  {
  }

  // Physical address of a root-table entry, or zero for an invalid index.
  [[nodiscard]] uintptr_t get_table_phys_addr (size_t index) const;

  phys_mem_reader *m_reader;
  const acpi_rsdt *m_rsdt;
  const acpi_xsdt *m_xsdt;
  size_t m_num_tables;
  uintptr_t m_root_table_addr;
  uintptr_t m_rsdp_addr;
};

// Returns the first table matching `sig` with a valid checksum, or nullptr.
[[nodiscard]] const acpi_sdt_header *
get_table_by_signature (const acpi_parser_interface &parser,
                        acpi_signature sig);

// Returns the first valid table of type T (matching T::SIGNATURE and
// header->length >= sizeof (T)), or nullptr if absent or truncated.
template <typename T>
[[nodiscard]] const T *
get_table_by_type (const acpi_parser_interface &parser)
{
  const acpi_sdt_header *header
      = get_table_by_signature (parser, T::SIGNATURE);
  if (header == nullptr)
    {
      return nullptr;
    }
  // sizeof(T) is the minimum accepted length, so optional trailing fields must
  // be omitted from the type when older tables can lack them.
  if (header->length < sizeof (T))
    {
      return nullptr;
    }
  return reinterpret_cast<const T *> (header);
}

// Checksum and root-table validation helpers (also useful for unit tests).
[[nodiscard]] uint8_t acpi_checksum (const void *buf, size_t len) noexcept;
[[nodiscard]] bool acpi_checksum_valid (const void *buf, size_t len) noexcept;
lx::result<const acpi_rsdt *>
validate_rsdt (phys_mem_reader &reader, uint32_t rsdt_pa, size_t *num_tables);
lx::result<const acpi_xsdt *>
validate_xsdt (phys_mem_reader &reader, uint64_t xsdt_pa, size_t *num_tables);

} // namespace acpi_lite

#endif // ACPI_LITE_ACPI_LITE_H
