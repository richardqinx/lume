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
 * Adapted from Fuchsia Zircon's lib/concurrent/copy.h and copy.cc (BSD-style
 * license).
 */
// Data-race-free word-atomic copy helpers for seqlock-protected payloads.

#ifndef CONCURRENT_COPY_H
#define CONCURRENT_COPY_H

#include <lib/concurrent/common.h>
#include <ktl/algorithm.h>
#include <ktl/atomic.h>
#include <ktl/bit.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <stddef.h>
#include <stdint.h>

namespace concurrent
{
namespace internal
{

template <typename T, copy_dir Direction, ktl::memory_order Order>
inline void
copy_element (void *raw_dst, const void *raw_src, size_t offset_bytes) noexcept
{
  using elem_type = ktl::remove_cv_t<T>;

  auto *src = reinterpret_cast<elem_type *> (
      reinterpret_cast<uint8_t *> (const_cast<void *> (raw_src))
      + offset_bytes);
  auto *dst = reinterpret_cast<elem_type *> (
      reinterpret_cast<uint8_t *> (raw_dst) + offset_bytes);

  static_assert ((Direction == copy_dir::TO
                  && (Order == ktl::memory_order_relaxed
                      || Order == ktl::memory_order_release))
                 || (Direction == copy_dir::FROM
                     && (Order == ktl::memory_order_relaxed
                         || Order == ktl::memory_order_acquire)));

  if constexpr (Direction == copy_dir::TO)
    {
      ktl::atomic_ref<elem_type> (*dst).store (*src, Order);
    }
  else
    {
      *dst = ktl::atomic_ref<elem_type> (*src).load (Order);
    }
}

template <copy_dir Dir, sync_opt SyncOpt, max_transfer_aligned MaxAligned>
inline void
well_defined_copy (void *dst, const void *src, size_t size_bytes) noexcept
{
  // Both pointers must share their offset within an eight-byte transfer unit.
  LX_DEBUG_ASSERT_MSG (
      (reinterpret_cast<uintptr_t> (src) & (MAX_TRANSFER_GRANULARITY - 1))
          == (reinterpret_cast<uintptr_t> (dst)
              & (MAX_TRANSFER_GRANULARITY - 1)),
      "src %p dst %p granularity %zu", src, dst, MAX_TRANSFER_GRANULARITY);
  LX_DEBUG_ASSERT (
      MaxAligned == max_transfer_aligned::NO
      || (reinterpret_cast<uintptr_t> (src) & (MAX_TRANSFER_GRANULARITY - 1))
             == 0);
  LX_DEBUG_ASSERT (
      MaxAligned == max_transfer_aligned::NO
      || (reinterpret_cast<uintptr_t> (dst) & (MAX_TRANSFER_GRANULARITY - 1))
             == 0);

  // Fences belong to the public inline wrappers, not individual transfers.
  static_assert (SyncOpt == sync_opt::ACQ_REL_OPS
                 || SyncOpt == sync_opt::NONE);

  if (size_bytes == 0)
    {
      return;
    }

  constexpr ktl::memory_order order
      = (SyncOpt == sync_opt::NONE)
            ? ktl::memory_order_relaxed
            : ((Dir == copy_dir::TO) ? ktl::memory_order_release
                                     : ktl::memory_order_acquire);

  // Reach eight-byte alignment first, unless the template guarantees it.
  size_t offset_bytes = 0;
  if constexpr (MaxAligned == max_transfer_aligned::NO)
    {
      const size_t current_alignment
          = reinterpret_cast<uintptr_t> (src) & (sizeof (uint64_t) - 1);
      if (current_alignment > 0)
        {
          const size_t align_bytes
              = ktl::min (size_bytes, sizeof (uint64_t) - current_alignment);
          switch (align_bytes)
            {
            case 1:
              copy_element<uint8_t, Dir, order> (dst, src, 0);
              break;
            case 2:
              copy_element<uint16_t, Dir, order> (dst, src, 0);
              break;
            case 3:
              copy_element<uint8_t, Dir, order> (dst, src, 0);
              copy_element<uint16_t, Dir, order> (dst, src, 1);
              break;
            case 4:
              copy_element<uint32_t, Dir, order> (dst, src, 0);
              break;
            case 5:
              copy_element<uint8_t, Dir, order> (dst, src, 0);
              copy_element<uint32_t, Dir, order> (dst, src, 1);
              break;
            case 6:
              copy_element<uint16_t, Dir, order> (dst, src, 0);
              copy_element<uint32_t, Dir, order> (dst, src, 2);
              break;
            case 7:
              copy_element<uint8_t, Dir, order> (dst, src, 0);
              copy_element<uint16_t, Dir, order> (dst, src, 1);
              copy_element<uint32_t, Dir, order> (dst, src, 3);
              break;
            default:
              LX_DEBUG_ASSERT (false);
            }
          offset_bytes += align_bytes;
        }
    }

  // Transfer the bulk with 64-bit atomics, then handle the trailing bytes
  // using smaller atomic units without reading beyond the requested range.
  static_assert (MAX_TRANSFER_GRANULARITY == sizeof (uint64_t));
  while (offset_bytes + sizeof (uint64_t) <= size_bytes)
    {
      copy_element<uint64_t, Dir, order> (dst, src, offset_bytes);
      offset_bytes += sizeof (uint64_t);
    }

  const size_t remainder = size_bytes - offset_bytes;
  if (remainder > 0)
    {
      switch (remainder)
        {
        case 1:
          copy_element<uint8_t, Dir, order> (dst, src, offset_bytes + 0);
          break;
        case 2:
          copy_element<uint16_t, Dir, order> (dst, src, offset_bytes + 0);
          break;
        case 3:
          copy_element<uint16_t, Dir, order> (dst, src, offset_bytes + 0);
          copy_element<uint8_t, Dir, order> (dst, src, offset_bytes + 2);
          break;
        case 4:
          copy_element<uint32_t, Dir, order> (dst, src, offset_bytes + 0);
          break;
        case 5:
          copy_element<uint32_t, Dir, order> (dst, src, offset_bytes + 0);
          copy_element<uint8_t, Dir, order> (dst, src, offset_bytes + 4);
          break;
        case 6:
          copy_element<uint32_t, Dir, order> (dst, src, offset_bytes + 0);
          copy_element<uint16_t, Dir, order> (dst, src, offset_bytes + 4);
          break;
        case 7:
          copy_element<uint32_t, Dir, order> (dst, src, offset_bytes + 0);
          copy_element<uint16_t, Dir, order> (dst, src, offset_bytes + 4);
          copy_element<uint8_t, Dir, order> (dst, src, offset_bytes + 6);
          break;
        default:
          LX_DEBUG_ASSERT (false);
        }
    }
}

} // namespace internal

// Copies `size_bytes` from `src` to `dst` using atomic stores into `dst` so
// concurrent well_defined_copy_from() readers never trigger C++ data races.
// `src` and `dst` must not overlap and must have equal alignment modulo 8.
// SyncOpt selects ordering as documented in common.h. WorstCaseAlignment is
// a caller guarantee; at least eight-byte alignment removes the initial
// alignment step. The guarantee applies to both source and destination.
template <sync_opt SyncOpt = sync_opt::ACQ_REL_OPS,
          size_t WorstCaseAlignment = 1>
inline void
well_defined_copy_to (void *dst, const void *src, size_t size_bytes) noexcept
{
  static_assert (ktl::has_single_bit (WorstCaseAlignment),
                 "WorstCaseAlignment must be a power of 2");
  constexpr internal::max_transfer_aligned mta
      = (WorstCaseAlignment >= internal::MAX_TRANSFER_GRANULARITY)
            ? internal::max_transfer_aligned::YES
            : internal::max_transfer_aligned::NO;

  if constexpr (SyncOpt == sync_opt::FENCE)
    {
      ktl::atomic_thread_fence (ktl::memory_order_release);
      internal::well_defined_copy<internal::copy_dir::TO, sync_opt::NONE,
                                  mta> (dst, src, size_bytes);
    }
  else
    {
      internal::well_defined_copy<internal::copy_dir::TO, SyncOpt, mta> (
          dst, src, size_bytes);
    }
}

// Copies `size_bytes` from `src` to `dst` using atomic loads from `src` so
// concurrent well_defined_copy_to() writers never trigger C++ data races.
// `src` and `dst` must not overlap and must have equal alignment modulo 8.
// SyncOpt and WorstCaseAlignment have the same meanings as for copy_to(). The
// FENCE mode issues its acquire fence after the entire transfer.
template <sync_opt SyncOpt = sync_opt::ACQ_REL_OPS,
          size_t WorstCaseAlignment = 1>
inline void
well_defined_copy_from (void *dst, const void *src, size_t size_bytes) noexcept
{
  static_assert (ktl::has_single_bit (WorstCaseAlignment),
                 "WorstCaseAlignment must be a power of 2");
  constexpr internal::max_transfer_aligned mta
      = (WorstCaseAlignment >= internal::MAX_TRANSFER_GRANULARITY)
            ? internal::max_transfer_aligned::YES
            : internal::max_transfer_aligned::NO;

  if constexpr (SyncOpt == sync_opt::FENCE)
    {
      internal::well_defined_copy<internal::copy_dir::FROM, sync_opt::NONE,
                                  mta> (dst, src, size_bytes);
      ktl::atomic_thread_fence (ktl::memory_order_acquire);
    }
  else
    {
      internal::well_defined_copy<internal::copy_dir::FROM, SyncOpt, mta> (
          dst, src, size_bytes);
    }
}

// Wraps a trivially copyable T so concurrent reads and updates use word-atomic
// transfers without UB or TSan data races.
template <typename T> class well_defined_copyable
{
public:
  static_assert (ktl::is_trivially_copyable_v<T>,
                 "T must be trivially copyable for well_defined_copyable");

  template <typename... Args,
            typename = ktl::enable_if_t<ktl::is_constructible_v<T, Args...>>>
  explicit well_defined_copyable (Args &&...args)
      : m_instance (ktl::forward<Args> (args)...)
  {
  }
  ~well_defined_copyable () = default;

  well_defined_copyable (const well_defined_copyable &) = delete;
  well_defined_copyable (well_defined_copyable &&) = delete;
  well_defined_copyable &operator= (const well_defined_copyable &) = delete;
  well_defined_copyable &operator= (well_defined_copyable &&) = delete;

  template <sync_opt SyncOpt = sync_opt::ACQ_REL_OPS>
  void
  read (T &dst,
        sync_opt_type<SyncOpt> = sync_opt_type<SyncOpt>{}) const noexcept
  {
    well_defined_copy_from<SyncOpt, alignof (T)> (&dst, &m_instance,
                                                  sizeof (T));
  }

  template <sync_opt SyncOpt = sync_opt::ACQ_REL_OPS>
  void
  update (const T &src,
          sync_opt_type<SyncOpt> = sync_opt_type<SyncOpt>{}) noexcept
  {
    well_defined_copy_to<SyncOpt, alignof (T)> (&m_instance, &src, sizeof (T));
  }

  // Direct read-only access permitted ONLY when the caller holds the exclusive
  // write side (no concurrent writers). Concurrent readers are harmless, but
  // even the exclusive writer must use update() for mutations so readers still
  // observe atomic transfers. This
  // returns const T& while deliberately requiring a non-const wrapper; shared
  // readers should use read() inside their validated read transaction.
  [[nodiscard]] const T &
  unsynchronized_get () noexcept
  {
    return m_instance;
  }

protected:
  T m_instance;
};

} // namespace concurrent

#endif // CONCURRENT_COPY_H
