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
// Internal atomic reference-counting base with adoption validation.
// Adapted from Zircon's fbl/ref_counted_internal.h.

#ifndef KBL_REF_COUNTED_INTERNAL_H
#define KBL_REF_COUNTED_INTERNAL_H

#include <stdint.h>

#include <ktl/atomic.h>
#include <lume/assert.h>

namespace kbl
{
namespace detail
{

template <bool EnableAdoptionValidator> class ref_counted_base
{
protected:
  constexpr ref_counted_base () noexcept : m_ref_count (PRE_ADOPT_SENTINEL) {}

  ~ref_counted_base ()
  {
    if constexpr (EnableAdoptionValidator)
      {
        // Reset back to pre-adopt sentinel to catch use-after-free.
        m_ref_count.store (PRE_ADOPT_SENTINEL, ktl::memory_order_release);
      }
  }

  void
  add_ref () const noexcept
  {
    const int32_t rc = m_ref_count.fetch_add (1, ktl::memory_order_relaxed);
    if constexpr (EnableAdoptionValidator)
      {
        LX_ASSERT_MSG (rc >= 1, "ref_count %d (0x%08x) < 1\n", rc,
                       static_cast<uint32_t> (rc));
      }
  }

  // Returns true when the caller dropped the final reference and must destroy
  // or recycle the object.  The release fetch_sub paired with the acquire
  // fence on the final decrement ensures all prior accesses happen-before
  // destruction.
  [[nodiscard]] bool
  release () const noexcept
  {
    const int32_t rc = m_ref_count.fetch_sub (1, ktl::memory_order_release);
    if constexpr (EnableAdoptionValidator)
      {
        LX_ASSERT_MSG (rc >= 1, "ref_count %d (0x%08x) < 1\n", rc,
                       static_cast<uint32_t> (rc));
      }

    if (rc == 1)
      {
        ktl::atomic_thread_fence (ktl::memory_order_acquire);
        return true;
      }

    return false;
  }

  [[nodiscard]] bool
  is_last_reference () const noexcept
  {
    return m_ref_count.load (ktl::memory_order_seq_cst) == 1;
  }

  void
  adopt () const noexcept
  {
    if constexpr (EnableAdoptionValidator)
      {
        int32_t expected = PRE_ADOPT_SENTINEL;
        const bool ok = m_ref_count.compare_exchange_strong (
            expected, 1, ktl::memory_order_acq_rel, ktl::memory_order_acquire);
        LX_ASSERT_MSG (ok, "ref_count (0x%08x) != sentinel (0x%08x)\n",
                       static_cast<uint32_t> (expected),
                       static_cast<uint32_t> (PRE_ADOPT_SENTINEL));
      }
    else
      {
        m_ref_count.store (1, ktl::memory_order_release);
      }
  }

  // Current ref count for debugging purposes only.
  [[nodiscard]] int
  ref_count_debug () const noexcept
  {
    return m_ref_count.load (ktl::memory_order_relaxed);
  }

  static constexpr int32_t PRE_ADOPT_SENTINEL
      = static_cast<int32_t> (0xC0000000U);
  mutable ktl::atomic<int32_t> m_ref_count;
};

} // namespace detail
} // namespace kbl

#endif // KBL_REF_COUNTED_INTERNAL_H
