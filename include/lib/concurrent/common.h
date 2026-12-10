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
 * Adapted from Fuchsia Zircon's lib/concurrent/common.h (BSD-style license).
 */
// Common synchronization option tags for concurrent copy and seqlock helpers.

#ifndef CONCURRENT_COMMON_H
#define CONCURRENT_COMMON_H

#include <stddef.h>
#include <stdint.h>

namespace concurrent
{

// Memory synchronization strategy for well_defined_copy_{to,from}() and
// seqlock: - ACQ_REL_OPS: acquire on every atomic load (from) / release on
// every atomic
//   store (to).
// - FENCE: relaxed atomic loads/stores bracketed by an acquire/release fence.
// - NONE: relaxed atomic loads/stores only (used when the enclosing seqlock
//   supplies the fence).
//
// FENCE places a release fence before publishing to shared memory, or an
// acquire fence after reading from it. NONE deliberately supplies no ordering
// beyond the atomic transfers themselves and is unusual outside an enclosing
// synchronization protocol. To read several objects in one seqlock transaction
// with a single acquire fence, place it on the last transfer:
//
//   well_defined_copy_from<sync_opt::NONE, alignof(foo)> (
//       &foo1, &shared_foo1, sizeof (foo1));
//   well_defined_copy_from<sync_opt::NONE, alignof(foo)> (
//       &foo2, &shared_foo2, sizeof (foo2));
//   well_defined_copy_from<sync_opt::NONE, alignof(bar)> (
//       &bar1, &shared_bar1, sizeof (bar1));
//   well_defined_copy_from<sync_opt::FENCE, alignof(bar)> (
//       &bar2, &shared_bar2, sizeof (bar2));
//
// For publishing with well_defined_copy_to(), the fence instead belongs on the
// first transfer. Fixing the final alignment to alignof(bar) also avoids the
// upstream example's incorrect use of alignof(foo) for a bar object.
enum class sync_opt
{
  ACQ_REL_OPS,
  FENCE,
  NONE,
};

// Tags enable argument-based deduction instead of explicit template syntax:
//
//   wrapped.read (destination, SYNC_OPT_FENCE);
//   wrapped.template read<sync_opt::FENCE> (destination);
//
// In generic code the tag form avoids the dependent-call `template` keyword.
template <sync_opt> struct sync_opt_type
{
};

inline constexpr sync_opt_type<sync_opt::ACQ_REL_OPS> SYNC_OPT_ACQ_REL_OPS{};
inline constexpr sync_opt_type<sync_opt::FENCE> SYNC_OPT_FENCE{};
inline constexpr sync_opt_type<sync_opt::NONE> SYNC_OPT_NONE{};

namespace internal
{

inline constexpr size_t MAX_TRANSFER_GRANULARITY = sizeof (uint64_t);

enum class copy_dir
{
  TO,
  FROM,
};

enum class max_transfer_aligned
{
  NO,
  YES,
};

} // namespace internal

} // namespace concurrent

#endif // CONCURRENT_COMMON_H
