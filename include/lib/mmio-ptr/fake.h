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
 * Adapted from Fuchsia Zircon's lib/mmio-ptr/fake.h (BSD-style license).
 */
// Helper to create an MMIO_PTR from a normal pointer in host tests.

#ifndef MMIO_PTR_FAKE_H
#define MMIO_PTR_FAKE_H

#include <lib/mmio-ptr/mmio-ptr.h>

// Convert an ordinary pointer explicitly for mock-driver MMIO accesses:
//
//   void check_buffer (uint8_t *buffer)
//   {
//     MMIO_PTR uint8_t *value_ptr = fake_mmio_ptr (buffer);
//     // Use the MMIO API even when the backing storage is ordinary RAM.
//     uint8_t value = mmio_read8 (&value_ptr[2]);
//   }
template <typename T>
constexpr inline MMIO_PTR auto *
fake_mmio_ptr (T *ptr) noexcept
{
  return (MMIO_PTR T *)ptr;
}

#endif // MMIO_PTR_FAKE_H
