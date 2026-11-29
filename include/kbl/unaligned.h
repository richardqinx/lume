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
// Load and store values at potentially unaligned addresses.
//
// Adapted from Zircon's fbl/unaligned.h for Lume's freestanding KTL.

#ifndef KBL_UNALIGNED_H
#define KBL_UNALIGNED_H

#include <ktl/array.h>
#include <ktl/bit.h>
#include <ktl/byte.h>

namespace kbl
{

// Loads a value of type T at a potentially unaligned address.
// T must be bit-castable (see ktl::bit_cast documentation).
template <typename T>
inline T
unaligned_load (const void *source)
{
  // This first allocates storage for the type and then performs a bit_cast to
  // "cast" (or "copy") the storage into an instance of T.  This is
  // equivalent to this logic:
  //   T tmp;
  //   __builtin_memcpy (&tmp, ...);
  //   return tmp;
  // but also works for types that are not default constructible.
  ktl::array<ktl::byte, sizeof (T)> tmp;
  __builtin_memcpy (tmp.data (), source, sizeof (T));
  return ktl::bit_cast<T> (tmp);
}

// Stores a value at a potentially unaligned destination address.
// T must be bit-castable (see ktl::bit_cast documentation).
template <typename T>
inline void
unaligned_store (void *dest, T value)
{
  __builtin_memcpy (dest, &value, sizeof (T));
}

} // namespace kbl

#endif // KBL_UNALIGNED_H
