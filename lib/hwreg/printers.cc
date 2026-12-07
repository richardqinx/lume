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
 * Adapted from Fuchsia Zircon's hwreg/printers.cc (BSD-style license).
 */
// Register field printer routines for hwreg.

#include <lib/hwreg/internal.h>
#include <stdio.h>

namespace hwreg
{

namespace internal
{

void
field_printer::print (uint64_t value, char *buf, size_t len) const
{
  if (len == 0)
    {
      return;
    }
  unsigned int num_bits = m_bit_high_incl - m_bit_low + 1;
  uint64_t mask = internal::compute_mask<uint64_t> (num_bits);
  uint64_t val = static_cast<uint64_t> ((value >> m_bit_low) & mask);
  int pad_len = static_cast<int> ((num_bits + 3) / 4);
  snprintf (buf, len,
            "%s[%" PRIu32 ":%" PRIu32 "]: 0x%0*" PRIx64 " (%" PRIu64 ")",
            m_name, m_bit_high_incl, m_bit_low, pad_len, val, val);
  buf[len - 1] = 0;
}

void
print_register_printf (const field_printer fields[], size_t num_fields,
                       uint64_t reg_value, uint64_t fields_mask,
                       int register_width_bytes)
{
  print_register ([] (const char *arg) { printf ("%s\n", arg); }, fields,
                  num_fields, reg_value, fields_mask, register_width_bytes);
}

} // namespace internal

} // namespace hwreg
