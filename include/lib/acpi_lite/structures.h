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
 * Adapted from Fuchsia Zircon's acpi_lite/structures.h (MIT license).
 */
// Static ACPI v6.3 table structure definitions.

#ifndef ACPI_LITE_STRUCTURES_H
#define ACPI_LITE_STRUCTURES_H

#include <lib/acpi_lite/internal.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace acpi_lite
{

// First byte and length of the x86 BIOS read-only area, [0xe0'000, 0xff'fff].
inline constexpr uintptr_t BIOS_READ_ONLY_AREA_START = 0xe0'000;
inline constexpr size_t BIOS_READ_ONLY_AREA_LENGTH = 0x20'000;

// 4-byte ASCII ACPI table signature stored in in-memory byte order.
struct __attribute__ ((packed)) acpi_signature
{
  // Integer whose native byte representation contains the four ASCII bytes.
  // On little-endian systems, "1234" has value 0x34'33'32'31; this is not a
  // big-endian integer encoding.
  uint32_t value;

  // Create an acpi_signature from a C-style string.
  acpi_signature () = default;
  explicit constexpr acpi_signature (const char (&name)[5]) noexcept
      : value (acpi_lite::host_to_be32 (
            (static_cast<uint32_t> (static_cast<uint8_t> (name[0])) << 24)
            | (static_cast<uint32_t> (static_cast<uint8_t> (name[1])) << 16)
            | (static_cast<uint32_t> (static_cast<uint8_t> (name[2])) << 8)
            | static_cast<uint32_t> (static_cast<uint8_t> (name[3]))))
  {
  }

  friend constexpr bool
  operator== (const acpi_signature &left, const acpi_signature &right) noexcept
  {
    return left.value == right.value;
  }

  friend constexpr bool
  operator!= (const acpi_signature &left, const acpi_signature &right) noexcept
  {
    return left.value != right.value;
  }

  // Write the 4-byte ASCII signature + NUL terminator into |buffer| (>= 5
  // bytes).
  void write_to_buffer (char *buffer) const noexcept;

  // ASCII length excludes the trailing NUL written by write_to_buffer().
  static constexpr size_t ASCII_LENGTH = 4;
};
static_assert (sizeof (acpi_signature) == 4);

// Root System Description Pointer (RSDP), ACPI v6.3 Section 5.2.5.3.
struct __attribute__ ((packed)) acpi_rsdp
{
  acpi_signature sig1; // "RSD "
  acpi_signature sig2; // "PTR "
  uint8_t checksum;
  uint8_t oemid[6];
  uint8_t revision;
  uint32_t rsdt_address;

  static constexpr acpi_signature SIGNATURE1 = acpi_signature ("RSD ");
  static constexpr acpi_signature SIGNATURE2 = acpi_signature ("PTR ");
};
static_assert (sizeof (acpi_rsdp) == 20);

struct __attribute__ ((packed)) acpi_rsdp_v2
{
  // rev 1
  acpi_rsdp v1;
  // rev 2+
  uint32_t length;
  uint64_t xsdt_address;
  uint8_t extended_checksum;
  uint8_t reserved[3];

  [[nodiscard]] size_t
  size () const noexcept
  {
    return length;
  }
};
static_assert (sizeof (acpi_rsdp_v2) == 36);

// Standard System Description Table Header, ACPI v6.3 Section 5.2.6.
struct __attribute__ ((packed)) acpi_sdt_header
{
  acpi_signature sig;
  uint32_t length;
  uint8_t revision;
  uint8_t checksum;
  uint8_t oemid[6];
  uint8_t oem_table_id[8];
  uint32_t oem_revision;
  uint32_t creator_id;
  uint32_t creator_revision;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return length;
  }
};
static_assert (sizeof (acpi_sdt_header) == 36);

// Root System Description Table (RSDT), ACPI v6.3 Section 5.2.7.
struct __attribute__ ((packed)) acpi_rsdt
{
  acpi_sdt_header header;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  [[nodiscard]] uint32_t
  addr32 (size_t index) const noexcept
  {
    uint32_t addr = 0;
    const auto *base = reinterpret_cast<const uint8_t *> (this)
                       + sizeof (acpi_rsdt) + index * sizeof (uint32_t);
    memcpy (&addr, base, sizeof (addr));
    return addr;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("RSDT");
};
static_assert (sizeof (acpi_rsdt) == 36);

// Extended System Description Table (XSDT), ACPI v6.3 Section 5.2.8.
struct __attribute__ ((packed)) acpi_xsdt
{
  acpi_sdt_header header;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  [[nodiscard]] uint64_t
  addr64 (size_t index) const noexcept
  {
    uint64_t addr = 0;
    const auto *base = reinterpret_cast<const uint8_t *> (this)
                       + sizeof (acpi_xsdt) + index * sizeof (uint64_t);
    memcpy (&addr, base, sizeof (addr));
    return addr;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("XSDT");
};
static_assert (sizeof (acpi_xsdt) == 36);

// ACPI Generic Address Structure, ACPI v6.3 Section 5.2.3.2.
struct __attribute__ ((packed)) acpi_generic_address
{
  uint8_t address_space_id;
  uint8_t register_bit_width;
  uint8_t register_bit_offset;
  uint8_t access_size;
  uint64_t address;
};
static_assert (sizeof (acpi_generic_address) == 12);

inline constexpr uint8_t ACPI_ADDR_SPACE_MEMORY = 0;
inline constexpr uint8_t ACPI_ADDR_SPACE_IO = 1;

// Fixed ACPI Description Table (FADT), ACPI v6.3 Section 5.2.9.
struct __attribute__ ((packed)) acpi_fadt
{
  acpi_sdt_header header;
  uint32_t firmware_ctrl;
  uint32_t dsdt;
  uint8_t reserved;
  uint8_t preferred_pm_profile;
  uint16_t sci_int;
  uint32_t smi_cmd;
  uint8_t acpi_enable;
  uint8_t acpi_disable;
  uint8_t s4bios_req;
  uint8_t pstate_cnt;
  uint32_t pm1a_evt_blk;
  uint32_t pm1b_evt_blk;
  uint32_t pm1a_cnt_blk;
  uint32_t pm1b_cnt_blk;
  uint32_t pm2_cnt_blk;
  uint32_t pm_tmr_blk;
  uint32_t gpe0_blk;
  uint32_t gpe1_blk;
  uint8_t pm1_evt_len;
  uint8_t pm1_cnt_len;
  uint8_t pm2_cnt_len;
  uint8_t pm_tmr_len;
  uint8_t gpe0_blk_len;
  uint8_t gpe1_blk_len;
  uint8_t gpe1_base;
  uint8_t cst_cnt;
  uint16_t p_lvl2_lat;
  uint16_t p_lvl3_lat;
  uint16_t flush_size;
  uint16_t flush_stride;
  uint8_t duty_offset;
  uint8_t duty_width;
  uint8_t day_alrm;
  uint8_t mon_alrm;
  uint8_t century;
  uint16_t iapc_boot_arch;
  uint8_t reserved2;
  uint32_t flags;
  acpi_generic_address reset_reg;
  uint8_t reset_value;
  uint16_t arm_boot_arch;
  uint8_t fadt_minor_version;
  uint64_t x_firmware_ctrl;
  uint64_t x_dsdt;
  acpi_generic_address x_pm1a_evt_blk;
  acpi_generic_address x_pm1b_evt_blk;
  acpi_generic_address x_pm1a_cnt_blk;
  acpi_generic_address x_pm1b_cnt_blk;
  acpi_generic_address x_pm2_cnt_blk;
  acpi_generic_address x_pm_tmr_blk;
  acpi_generic_address x_gpe0_blk;
  acpi_generic_address x_gpe1_blk;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  // Optional ACPI 6.3 section 4.8.3.7 trailing fields are deliberately absent:
  // acpi_generic_address sleep_control_reg;
  // acpi_generic_address sleep_status_reg;
  // uint64_t hypervisor_vendor_identity;
  // Requiring them in sizeof(acpi_fadt) would reject valid shorter tables.
  static constexpr acpi_signature SIGNATURE = acpi_signature ("FACP");
};
static_assert (sizeof (acpi_fadt) == 244);

// Firmware ACPI Control Structure (FACS), ACPI v6.3 Section 5.2.10.
struct __attribute__ ((packed)) acpi_facs
{
  acpi_signature sig;
  uint32_t length;
  uint32_t hardware_signature;
  uint32_t firmware_waking_vector;
  uint32_t global_lock;
  uint32_t flags;
  uint64_t x_firmware_waking_vector;
  uint8_t version;
  uint8_t reserved[3];
  uint32_t ospm_flags;
  uint8_t reserved2[24];

  [[nodiscard]] size_t
  size () const noexcept
  {
    return length;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("FACS");
};
static_assert (sizeof (acpi_facs) == 64);

// Multiple APIC Description Table (MADT), ACPI v6.3 Section 5.2.12.
struct __attribute__ ((packed)) acpi_madt_table
{
  acpi_sdt_header header;
  uint32_t local_int_controller_address;
  uint32_t flags;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("APIC");
};
static_assert (sizeof (acpi_madt_table) == 44);

inline constexpr uint32_t ACPI_MADT_TABLE_FLAG_PCAT_COMPAT = 0x1;

struct __attribute__ ((packed)) acpi_sub_table_header
{
  uint8_t type;
  uint8_t length;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return length;
  }
};
static_assert (sizeof (acpi_sub_table_header) == 2);

// High Precision Event Timer Table (HPET).
struct __attribute__ ((packed)) acpi_hpet_table
{
  acpi_sdt_header header;
  uint32_t id;
  acpi_generic_address address;
  uint8_t sequence;
  uint16_t minimum_tick;
  uint8_t flags;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("HPET");
};
static_assert (sizeof (acpi_hpet_table) == 56);

// System Resource Affinity Table (SRAT), ACPI v6.3 Section 5.2.16.
struct __attribute__ ((packed)) acpi_srat_table
{
  acpi_sdt_header header;
  uint32_t reserved; // should be 1
  uint64_t reserved2;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("SRAT");
};
static_assert (sizeof (acpi_srat_table) == 48);

// SRAT Type 0: Processor Local APIC/SAPIC Affinity, ACPI v6.3 Section
// 5.2.16.1.
inline constexpr uint8_t ACPI_SRAT_TYPE_PROCESSOR_AFFINITY = 0;
struct __attribute__ ((packed)) acpi_srat_processor_affinity_entry
{
  acpi_sub_table_header header;
  uint8_t proximity_domain_low;
  uint8_t apic_id;
  uint32_t flags;
  uint8_t sapic_eid;
  uint8_t proximity_domain_high[3];
  uint32_t clock_domain;

  [[nodiscard]] uint32_t proximity_domain () const noexcept;
  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_srat_processor_affinity_entry) == 16);

inline constexpr uint32_t ACPI_SRAT_FLAG_ENABLED = 1;

// SRAT Type 1: Memory Affinity, ACPI v6.3 Section 5.2.16.2.
inline constexpr uint8_t ACPI_SRAT_TYPE_MEMORY_AFFINITY = 1;
struct __attribute__ ((packed)) acpi_srat_memory_affinity_entry
{
  acpi_sub_table_header header;
  uint32_t proximity_domain;
  uint16_t reserved;
  uint32_t base_address_low;
  uint32_t base_address_high;
  uint32_t length_low;
  uint32_t length_high;
  uint32_t reserved2;
  uint32_t flags;
  uint32_t reserved3;
  uint32_t reserved4;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_srat_memory_affinity_entry) == 40);

// SRAT Type 2: Processor x2APIC Affinity, ACPI v6.3 Section 5.2.16.3.
inline constexpr uint8_t ACPI_SRAT_TYPE_PROCESSOR_X2APIC_AFFINITY = 2;
struct __attribute__ ((packed)) acpi_srat_processor_x2apic_affinity_entry
{
  acpi_sub_table_header header;
  uint16_t reserved;
  uint32_t proximity_domain;
  uint32_t x2apic_id;
  uint32_t flags;
  uint32_t clock_domain;
  uint32_t reserved2;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_srat_processor_x2apic_affinity_entry) == 24);

// MADT Type 0: Processor Local APIC, ACPI v6.3 Section 5.2.12.2.
inline constexpr uint8_t ACPI_MADT_TYPE_LOCAL_APIC = 0;
struct __attribute__ ((packed)) acpi_madt_local_apic_entry
{
  acpi_sub_table_header header;
  uint8_t processor_id;
  uint8_t apic_id;
  uint32_t flags;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_madt_local_apic_entry) == 8);

inline constexpr uint32_t ACPI_MADT_FLAG_ENABLED = 0x1;

// MADT Type 1: I/O APIC, ACPI v6.3 Section 5.2.12.3.
inline constexpr uint8_t ACPI_MADT_TYPE_IO_APIC = 1;
struct __attribute__ ((packed)) acpi_madt_io_apic_entry
{
  acpi_sub_table_header header;
  uint8_t io_apic_id;
  uint8_t reserved;
  uint32_t io_apic_address;
  uint32_t global_system_interrupt_base;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_madt_io_apic_entry) == 12);

// MADT Type 2: Interrupt Source Override, ACPI v6.3 Section 5.2.12.5.
inline constexpr uint8_t ACPI_MADT_TYPE_INT_SOURCE_OVERRIDE = 2;
struct __attribute__ ((packed)) acpi_madt_int_source_override_entry
{
  acpi_sub_table_header header;
  uint8_t bus;
  uint8_t source;
  uint32_t global_sys_interrupt;
  uint16_t flags;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_madt_int_source_override_entry) == 10);

inline constexpr uint16_t ACPI_MADT_FLAG_POLARITY_CONFORMS = 0b00;
inline constexpr uint16_t ACPI_MADT_FLAG_POLARITY_HIGH = 0b01;
inline constexpr uint16_t ACPI_MADT_FLAG_POLARITY_LOW = 0b11;
inline constexpr uint16_t ACPI_MADT_FLAG_POLARITY_MASK = 0b11;

inline constexpr uint16_t ACPI_MADT_FLAG_TRIGGER_CONFORMS = 0b0000;
inline constexpr uint16_t ACPI_MADT_FLAG_TRIGGER_EDGE = 0b0100;
inline constexpr uint16_t ACPI_MADT_FLAG_TRIGGER_LEVEL = 0b1100;
inline constexpr uint16_t ACPI_MADT_FLAG_TRIGGER_MASK = 0b1100;

// MADT Type 5: Local APIC Address Override, ACPI v6.3 Section 5.2.12.8.
inline constexpr uint8_t ACPI_MADT_TYPE_LOCAL_APIC_ADDR_OVERRIDE = 5;
struct __attribute__ ((packed)) acpi_madt_local_apic_addr_override_entry
{
  acpi_sub_table_header header;
  uint16_t reserved;
  uint64_t local_apic_address;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_madt_local_apic_addr_override_entry) == 12);

// MADT Type 9: Processor Local x2APIC, ACPI v6.3 Section 5.2.12.12.
inline constexpr uint8_t ACPI_MADT_TYPE_LOCAL_X2APIC = 9;
struct __attribute__ ((packed)) acpi_madt_local_x2apic_entry
{
  acpi_sub_table_header header;
  uint16_t reserved;
  uint32_t x2apic_id;
  uint32_t flags;
  uint32_t acpi_processor_uid;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }
};
static_assert (sizeof (acpi_madt_local_x2apic_entry) == 16);

// Debug Port Table 2 (DBG2).
struct __attribute__ ((packed)) acpi_dbg2_table
{
  acpi_sdt_header header;
  uint32_t offset;
  uint32_t num_entries;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return header.length;
  }

  static constexpr acpi_signature SIGNATURE = acpi_signature ("DBG2");
};
static_assert (sizeof (acpi_dbg2_table) == 44);

struct __attribute__ ((packed)) acpi_dbg2_device
{
  uint8_t revision;
  uint16_t length;
  uint8_t register_count;
  uint16_t namepath_length;
  uint16_t namepath_offset;
  uint16_t oem_data_length;
  uint16_t oem_data_offset;
  uint16_t port_type;
  uint16_t port_subtype;
  uint16_t reserved;
  uint16_t base_address_offset;
  uint16_t address_size_offset;

  [[nodiscard]] size_t
  size () const noexcept
  {
    return length;
  }
};
static_assert (sizeof (acpi_dbg2_device) == 22);

inline constexpr uint16_t ACPI_DBG2_TYPE_SERIAL_PORT = 0x8000;
inline constexpr uint16_t ACPI_DBG2_TYPE_1394_PORT = 0x8001;
inline constexpr uint16_t ACPI_DBG2_TYPE_USB_PORT = 0x8002;
inline constexpr uint16_t ACPI_DBG2_TYPE_NET_PORT = 0x8003;

inline constexpr uint16_t ACPI_DBG2_SUBTYPE_16550_COMPATIBLE = 0x0000;
inline constexpr uint16_t ACPI_DBG2_SUBTYPE_16550_SUBSET = 0x0001;
inline constexpr uint16_t ACPI_DBG2_SUBTYPE_1394_STANDARD = 0x0000;
inline constexpr uint16_t ACPI_DBG2_SUBTYPE_USB_XHCI = 0x0000;
inline constexpr uint16_t ACPI_DBG2_SUBTYPE_USB_EHCI = 0x0001;

} // namespace acpi_lite

#endif // ACPI_LITE_STRUCTURES_H
