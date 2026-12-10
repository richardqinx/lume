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
 * Adapted from Fuchsia Zircon's hwreg/pio.h (BSD-style license).
 */
// Port I/O (and scaled MMIO-PIO) register providers for hwreg.

#ifndef HWREG_PIO_H
#define HWREG_PIO_H

#include <lib/hwreg/mmio.h>
#include <ktl/type_traits.h>
#include <ktl/variant.h>
#include <lume/assert.h>
#include <stdint.h>

namespace hwreg
{

// This is used for PIO via mmio, where a 1-byte port offset is scaled to
// correspond to a 4-byte mmio address.
using register_mmio_pio = register_mmio_scaled<uint32_t>;

#if defined(__x86_64__) || defined(__i386__)

// This can be passed to read_from and write_to methods. The register_addr
// object passes uint32_t even though port addresses are only 16 bits. This can
// either be used default-constructed where the register_addr contains the full
// I/O port address, or be constructed with a base port address that is added
// to the value stored in the register_addr.
class register_direct_pio
{
public:
  register_direct_pio () = default;
  explicit register_direct_pio (uint16_t base) noexcept : m_base (base) {}

  template <typename IntType>
  void
  write (IntType value, uint32_t port) const noexcept
  {
    static_assert (internal::is_supported_int<IntType>::value,
                   "unsupported register access width");
    if constexpr (sizeof (value) == sizeof (uint64_t))
      {
        write (static_cast<uint32_t> (value), port);
        write (static_cast<uint32_t> (value >> 32), port + 1);
      }
    else
      {
        uint16_t p = adjust_port (port);
        // The "a" constraint means the A register, so %al, %ax, or %eax,
        // depending on the type of the value. The "N" constraint means an 8-bit
        // immediate, so use that if it's constant and fits; otherwise the "d"
        // constraint means the D register, i.e. %dx for uint16_t.
        __asm__ volatile ("out %[v], %[p]" : : [v] "a"(value), [p] "Nd"(p));
      }
  }

  template <typename IntType>
  [[nodiscard]] IntType
  read (uint32_t port) const noexcept
  {
    static_assert (internal::is_supported_int<IntType>::value,
                   "unsupported register access width");
    IntType value = 0;
    if constexpr (sizeof (value) == sizeof (uint64_t))
      {
        auto lo = read<uint32_t> (port);
        auto hi = read<uint32_t> (port + 1);
        value = (static_cast<IntType> (hi) << 32) | lo;
      }
    else
      {
        uint16_t p = adjust_port (port);
        // Same operands as above, except "=a" for output to the A register, and
        // the opposite order in the assembly syntax.
        __asm__ volatile ("in %[p], %[v]" : [v] "=a"(value) : [p] "Nd"(p));
      }
    return value;
  }

private:
  uint16_t
  adjust_port (uint32_t offset) const noexcept
  {
    uint16_t p = static_cast<uint16_t> (offset);
    LX_DEBUG_ASSERT (p == offset);
    p = static_cast<uint16_t> (m_base + p);
    LX_DEBUG_ASSERT (p == m_base + offset);
    return p;
  }

  uint16_t m_base = 0;
};

static_assert (ktl::is_copy_constructible_v<register_direct_pio>);

// This can be default-constructed or constructed with a uint16_t argument to
// do direct PIO; or constructed with a pointer argument to do PIO via mmio,
// where a 1-byte port offset is scaled to correspond to a 4-byte mmio address.
using register_pio = ktl::variant<register_direct_pio, register_mmio_pio>;
static_assert (internal::is_variant_v<register_pio>);
static_assert (ktl::is_copy_constructible_v<register_pio>);

#else

// Only x86 has direct PIO, so this is always mapped to mmio.
using register_pio = register_mmio_pio;

#endif

} // namespace hwreg

#endif // HWREG_PIO_H
