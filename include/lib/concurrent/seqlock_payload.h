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
 * Adapted from Fuchsia Zircon's lib/concurrent/seqlock_payload.h (BSD-style
 * license).
 */
// Payload wrapper paired with concurrent::seqlock for race-free snapshots.

#ifndef CONCURRENT_SEQLOCK_PAYLOAD_H
#define CONCURRENT_SEQLOCK_PAYLOAD_H

#include <lib/concurrent/common.h>
#include <lib/concurrent/copy.h>
#include <ktl/utility.h>

namespace concurrent
{

template <typename T, typename SeqLockType>
class seqlock_payload : protected well_defined_copyable<T>
{
public:
  // The lock selects per-transfer ordering or supplies its own fences.
  static constexpr sync_opt COPY_SYNC_OPT = SeqLockType::COPY_WRAPPER_SYNC_OPT;

  template <typename... Args>
  explicit seqlock_payload (Args &&...args)
      : well_defined_copyable<T> (ktl::forward<Args> (args)...)
  {
    static_assert (COPY_SYNC_OPT == sync_opt::ACQ_REL_OPS
                   || COPY_SYNC_OPT == sync_opt::NONE);
  }
  ~seqlock_payload () = default;

  seqlock_payload (const seqlock_payload &) = delete;
  seqlock_payload (seqlock_payload &&) = delete;
  seqlock_payload &operator= (const seqlock_payload &) = delete;
  seqlock_payload &operator= (seqlock_payload &&) = delete;

  // Snapshot into dst using the associated lock's ordering policy.
  void
  read (T &dst) const noexcept
  {
    well_defined_copyable<T>::template read<COPY_SYNC_OPT> (dst);
  }

  // Publish src using the associated lock's ordering policy.
  void
  update (const T &src) noexcept
  {
    well_defined_copyable<T>::template update<COPY_SYNC_OPT> (src);
  }

  // Mutable reference for in-place relaxed-atomic updates under FENCE mode.
  // Call only while holding the exclusive writer lock, and perform every
  // store through a relaxed atomic operation; plain writes still race with
  // concurrent readers. The lock supplies the surrounding release fences.
  [[nodiscard]] T &
  begin_in_place_update () noexcept
  {
    static_assert (
        SeqLockType::SYNC_OPT == sync_opt::FENCE,
        "in-place updates require a seqlock configured with sync_opt::FENCE");
    return well_defined_copyable<T>::m_instance;
  }

  // Expose the base's direct read access, with the same no-writer requirement.
  using well_defined_copyable<T>::unsynchronized_get;
};

} // namespace concurrent

#endif // CONCURRENT_SEQLOCK_PAYLOAD_H
