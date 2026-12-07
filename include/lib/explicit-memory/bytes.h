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
 * Adapted from Fuchsia Zircon's explicit-memory/bytes.h (BSD-style license).
 */
// Non-elidable memory copy/set routines and RAII zero-on-exit guard.

#ifndef EXPLICIT_MEMORY_BYTES_H
#define EXPLICIT_MEMORY_BYTES_H

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

  // Like memcpy(), but guaranteed not to be optimized away.  Suitable for
  // snapshotting shared data from an untrusted source so subsequent reads of
  // `dst` cannot be reloaded from `src`.
  void *mandatory_memcpy (void *dst, const void *src, size_t n);

  // Like memset(), but guaranteed not to be optimized away even if `dst` is
  // never read again.  Suitable for wiping buffers containing sensitive data.
  void *mandatory_memset (void *dst, int c, size_t n);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus

#include <ktl/type_traits.h>

namespace explicit_memory
{

// Guarantees that the wrapped array of `len` elements is zeroed via
// mandatory_memset() when this guard leaves scope.
template <typename T>
  requires (ktl::is_standard_layout_v<T> && ktl::is_trivially_copyable_v<T>)
class zero_dtor
{
public:
  zero_dtor (T *array, size_t len) noexcept : m_array (array), m_len (len) {}

  ~zero_dtor () noexcept
  {
    mandatory_memset (static_cast<void *> (m_array), 0, sizeof (T) * m_len);
  }

  zero_dtor (const zero_dtor &) = delete;
  zero_dtor &operator= (const zero_dtor &) = delete;
  zero_dtor (zero_dtor &&) = delete;
  zero_dtor &operator= (zero_dtor &&) = delete;

private:
  T *const m_array;
  const size_t m_len;
};

} // namespace explicit_memory

#endif // __cplusplus

#endif // EXPLICIT_MEMORY_BYTES_H
