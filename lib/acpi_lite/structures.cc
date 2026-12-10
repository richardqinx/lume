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
 * Adapted from Fuchsia Zircon's acpi_lite/structures.cc (MIT license).
 */
// Helper methods for static ACPI table structures.

#include <lib/acpi_lite/structures.h>
#include <stdint.h>
#include <string.h>

namespace acpi_lite
{

// Write the signature into the given buffer.
//
// buffer must have a length of at least 5.
void
acpi_signature::write_to_buffer (char *buffer) const noexcept
{
  memcpy (buffer, &value, sizeof (acpi_signature));
  buffer[sizeof (acpi_signature)] = '\0';
}

uint32_t
acpi_srat_processor_affinity_entry::proximity_domain () const noexcept
{
  uint32_t domain = proximity_domain_low;
  domain |= static_cast<uint32_t> (proximity_domain_high[0]) << 8;
  domain |= static_cast<uint32_t> (proximity_domain_high[1]) << 16;
  domain |= static_cast<uint32_t> (proximity_domain_high[2]) << 24;
  return domain;
}

} // namespace acpi_lite
