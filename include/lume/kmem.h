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

// Explicit kernel heap allocation with slab size classes and large Buddy
// blocks.

#ifndef LUME_KMEM_H
#define LUME_KMEM_H

#include <ktl/algorithm.h>
#include <ktl/bit.h>
#include <ktl/new.h>
#include <ktl/utility.h>
#include <lume/pool_cache.h>

// Power-of-two classes from 16 through 4096 bytes, inclusive.
inline constexpr size_t KMEM_NUM_CLASSES = 9;

// Single-CPU boot initialization after PMM registration. Bootstraps the cache
// backend and publishes all size classes; returns LX_OK or the init error.
[[nodiscard]] lx_status_t kmem_init () noexcept;

// Requires !in_hard_irq (); SLEEP also requires can_sleep (). Returns
// BAD_STATE before init, INVALID_ARGS for zero size, OUT_OF_RANGE above
// 4 MiB, or an allocation error. ZERO clears at least the requested size.
[[nodiscard]] lx::result<void *> kmem_alloc (size_t size,
                                             alloc_flags flags) noexcept;

// Null is a no-op. Otherwise ptr and size must match a live allocation, and
// the caller must satisfy !in_hard_irq (). Incorrect ownership asserts.
void kmem_free (void *ptr, size_t size) noexcept;

// Allocates and placement-constructs T, forwarding allocation failures. Uses
// kmem_alloc's context contract; T's alignment must fit its allocation class.
template <class T, class... Args>
[[nodiscard]] lx::result<T *>
kmem_new (alloc_flags flags, Args &&...args) noexcept
{
  static_assert (
      alignof (T)
      <= (sizeof (T) > PAGE_SIZE
              ? PAGE_SIZE
              : ktl::min (ktl::bit_ceil (ktl::max (sizeof (T), size_t{ 16 })),
                          size_t{ 64 })));

  lx::result<void *> storage = kmem_alloc (sizeof (T), flags);
  if (storage.is_error ())
    {
      return storage.take_error ();
    }

  return lx::ok (::new (storage.value ()) T (ktl::forward<Args> (args)...));
}

// Explicitly destructs and releases a kmem_new object. Null is a no-op;
// otherwise uses kmem_free's context and exclusive-ownership contract.
template <class T>
void
kmem_delete (T *ptr) noexcept
{
  if (ptr != nullptr)
    {
      ptr->~T ();
      kmem_free (ptr, sizeof (T));
    }
}

#endif // LUME_KMEM_H
