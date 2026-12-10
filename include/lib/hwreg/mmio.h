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
 * Adapted from Fuchsia Zircon's hwreg/mmio.h (BSD-style license).
 */
// MMIO register I/O provider for hwreg.

#ifndef HWREG_MMIO_H
#define HWREG_MMIO_H

#include <lib/hwreg/internal.h>
#include <ktl/byte.h>
#include <ktl/type_traits.h>
#include <lib/mmio-ptr/mmio-ptr.h>
#include <stdint.h>

namespace hwreg
{

// This can be passed to read_from and write_to methods. The register_addr
// object holds an offset from an MMIO base address stored in this object.
//
// The template parameter defines a type meant to be used for MMIO operations
// (read/write). This implies that values are casted to and from
// |ForcedAccessType|. This affects register offsets as well, since offsets
// will be scaled with by
// |sizeof(ForcedAccessType)|.
//
// |ForcedAccessType = void| is a special case where unscaled and unconstrained MMIO operations are
// performed; that is no casting is performed between types and no scaling is
// applied to the offsets.
template <typename ForcedAccessType = void> class register_mmio_scaled
{
public:
  explicit register_mmio_scaled (volatile void *mmio) noexcept
      : m_mmio (init_ptr (mmio))
  {
  }

  explicit register_mmio_scaled (uintptr_t mmio) noexcept
      : m_mmio (reinterpret_cast<MMIO_PTR volatile ktl::byte *> (mmio))
  {
  }

  // write |val| to the |sizeof(IntType)| byte field located |offset| bytes
  // from
  // |base()|.
  template <typename IntType>
  void
  write (IntType val, uint32_t offset) const noexcept
  {
    static_assert (sizeof (IntType) <= sizeof (io_type<IntType>));
    mmio_write (static_cast<io_type<IntType>> (val),
                mmio_ptr<io_type<IntType>> (offset));
  }

  // read the value of the |sizeof(IntType)| byte field located |offset| bytes
  // from
  // |base()|.
  template <typename IntType>
  [[nodiscard]] IntType
  read (uint32_t offset) const noexcept
  {
    static_assert (sizeof (IntType) <= sizeof (io_type<IntType>));
    return static_cast<IntType> (
        mmio_read (mmio_ptr<const io_type<IntType>> (offset)));
  }

  [[nodiscard]] uintptr_t
  base () const noexcept
  {
    return reinterpret_cast<uintptr_t> (m_mmio);
  }

private:
  static_assert (
      ktl::is_void_v<ForcedAccessType>
          || hwreg::internal::is_supported_int<ForcedAccessType>::value,
      "unsupported forced MMIO access type");

  template <typename IntType>
  using io_type = ktl::conditional_t<ktl::is_void_v<ForcedAccessType>, IntType,
                                     ForcedAccessType>;

  static constexpr uint32_t SCALE
      = sizeof (ktl::conditional_t<ktl::is_void_v<ForcedAccessType>, char,
                                   ForcedAccessType>);

  static MMIO_PTR volatile ktl::byte *
  init_ptr (volatile void *ptr) noexcept
  {
    uintptr_t addr = reinterpret_cast<uintptr_t> (ptr);
    return reinterpret_cast<MMIO_PTR volatile ktl::byte *> (addr);
  }

  template <typename U>
  MMIO_PTR volatile U *
  mmio_ptr (uint32_t offset) const noexcept
  {
    using ptr_type = MMIO_PTR volatile U *;
    using int_type = ktl::remove_const_t<U>;
    static_assert (internal::is_supported_int<int_type>::value,
                   "unsupported register access width");
    MMIO_PTR volatile ktl::byte *addr = m_mmio + (offset * SCALE);
    return reinterpret_cast<ptr_type> (addr);
  }

  MMIO_PTR volatile ktl::byte *m_mmio = nullptr;
};

using register_mmio = register_mmio_scaled<>;
static_assert (ktl::is_copy_constructible_v<register_mmio>);

} // namespace hwreg

#endif // HWREG_MMIO_H
