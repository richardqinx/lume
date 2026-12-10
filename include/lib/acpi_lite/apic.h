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
 * Adapted from Fuchsia Zircon's acpi_lite/apic.h (MIT license).
 */
// ACPI MADT Local APIC, I/O APIC, and ISA interrupt override enumeration.

#ifndef ACPI_LITE_APIC_H
#define ACPI_LITE_APIC_H

#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/structures.h>
#include <kbl/inline_function.h>
#include <lume/status.h>

namespace acpi_lite
{

// Each enumerator calls callback once per matching entry. Parsing failures and
// non-LX_OK callback results stop iteration and are returned unchanged.
// Entries borrow table storage and are valid only while that storage lives.

// Enumerates all enabled Processor Local APIC entries in MADT (ACPI v6.3
// Section 5.2.12.2). Stops early and returns any non-LX_OK callback status.
lx_status_t enumerate_processor_local_apics (
    const acpi_parser_interface &parser,
    const kbl::inline_function<
        lx_status_t (const acpi_madt_local_apic_entry &)> &callback);

// Enumerates all I/O APIC entries in MADT (ACPI v6.3 Section 5.2.12.3).
lx_status_t enumerate_io_apics (
    const acpi_parser_interface &parser,
    const kbl::inline_function<lx_status_t (const acpi_madt_io_apic_entry &)>
        &callback);

// Enumerates all ISA Interrupt Source Override entries in MADT (ACPI v6.3
// Section 5.2.12.5).
// The default routing maps legacy ISA interrupts to the corresponding GSI;
// override records describe exceptions to that assumption.
lx_status_t enumerate_io_apic_isa_overrides (
    const acpi_parser_interface &parser,
    const kbl::inline_function<
        lx_status_t (const acpi_madt_int_source_override_entry &)> &callback);

// Enumerates Local APIC Address Override entries in MADT (ACPI v6.3 Section
// 5.2.12.8).
lx_status_t enumerate_local_apic_addr_overrides (
    const acpi_parser_interface &parser,
    const kbl::inline_function<lx_status_t (
        const acpi_madt_local_apic_addr_override_entry &)> &callback);

// Enumerates all enabled Processor Local x2APIC entries in MADT (ACPI v6.3
// Section 5.2.12.12).
lx_status_t enumerate_processor_local_x2apics (
    const acpi_parser_interface &parser,
    const kbl::inline_function<
        lx_status_t (const acpi_madt_local_x2apic_entry &)> &callback);

} // namespace acpi_lite

#endif // ACPI_LITE_APIC_H
