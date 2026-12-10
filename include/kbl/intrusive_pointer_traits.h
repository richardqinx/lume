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
 */
// Pointer traits for intrusive containers (raw, unique_ptr, ref_ptr).
// Adapted from Zircon's fbl/intrusive_pointer_traits.h.

#ifndef KBL_INTRUSIVE_POINTER_TRAITS_H
#define KBL_INTRUSIVE_POINTER_TRAITS_H

#include <kbl/ref_ptr.h>
#include <ktl/unique_ptr.h>
#include <stddef.h>
#include <stdint.h>

namespace kbl
{
namespace detail
{

// Controls which pointer types are permitted in intrusive containers.
// Containers store raw links internally.  leak transfers a managed reference
// into those links without releasing it, and reclaim reconstructs the pointer
// when an element is removed.  get_raw only borrows; copy, when supported,
// creates another pointer with the pointer type's normal ownership semantics.
// IS_MANAGED determines whether clearing a container releases references;
// CAN_COPY determines whether copying insertion overloads are available.
template <typename T> struct container_ptr_traits;

// Traits for unmanaged raw pointers.
template <typename T> struct container_ptr_traits<T *>
{
  using value_type = T;
  using ref_type = T &;
  using const_ref_type = const T &;
  using ptr_type = T *;
  using const_ptr_type = const T *;
  using raw_ptr_type = T *;
  using const_raw_ptr_type = const T *;

  static constexpr bool IS_MANAGED = false;
  static constexpr bool CAN_COPY = true;

  static inline T *
  get_raw (const ptr_type &ptr) noexcept
  {
    return ptr;
  }

  static inline T *
  copy (const raw_ptr_type &ptr) noexcept
  {
    return ptr;
  }

  [[nodiscard]] static inline raw_ptr_type
  leak (ptr_type &ptr) noexcept
  {
    return ptr;
  }

  static inline ptr_type
  reclaim (raw_ptr_type ptr) noexcept
  {
    return ptr;
  }
};

// Traits for ktl::unique_ptr<T, Deleter> (array forms are unsupported).
template <typename T, typename Deleter>
struct container_ptr_traits<::ktl::unique_ptr<T, Deleter>>
{
  using value_type = T;
  using ref_type = T &;
  using const_ref_type = const T &;
  using ptr_type = ::ktl::unique_ptr<T, Deleter>;
  using const_ptr_type = ::ktl::unique_ptr<const T, Deleter>;
  using raw_ptr_type = T *;
  using const_raw_ptr_type = const T *;

  static constexpr bool IS_MANAGED = true;
  static constexpr bool CAN_COPY = false;

  static inline T *
  get_raw (const ptr_type &ptr) noexcept
  {
    return ptr.get ();
  }

  [[nodiscard]] static inline raw_ptr_type
  leak (ptr_type &ptr) noexcept
  {
    return ptr.release ();
  }

  static inline ptr_type
  reclaim (raw_ptr_type ptr) noexcept
  {
    return ptr_type (ptr);
  }
};

// Traits for intrusively reference-counted kbl::ref_ptr<T>.
template <typename T> struct container_ptr_traits<::kbl::ref_ptr<T>>
{
  using value_type = T;
  using ref_type = T &;
  using const_ref_type = const T &;
  using ptr_type = ::kbl::ref_ptr<T>;
  using const_ptr_type = ::kbl::ref_ptr<const T>;
  using raw_ptr_type = T *;
  using const_raw_ptr_type = const T *;

  static constexpr bool IS_MANAGED = true;
  static constexpr bool CAN_COPY = true;

  static inline T *
  get_raw (const ptr_type &ptr) noexcept
  {
    return ptr.get ();
  }

  static inline ptr_type
  copy (const raw_ptr_type &ptr) noexcept
  {
    return ptr_type (ptr);
  }

  [[nodiscard]] static inline raw_ptr_type
  leak (ptr_type &ptr) noexcept
  {
    return ::kbl::export_to_raw_ptr (&ptr);
  }

  static inline ptr_type
  reclaim (raw_ptr_type ptr) noexcept
  {
    return ::kbl::import_from_raw_ptr (ptr);
  }
};

} // namespace detail
} // namespace kbl

#endif // KBL_INTRUSIVE_POINTER_TRAITS_H
