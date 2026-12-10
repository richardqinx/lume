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
// Host implementation declarations for arch_timer.h.

#ifndef TESTS_HOST_ARCH_TIMER_OPS_H
#define TESTS_HOST_ARCH_TIMER_OPS_H

#include <stdint.h>

#include <ktl/atomic.h>
#include <lume/arch_timer.h>

// Implemented in tests/host/timer_host.cc.
[[nodiscard]] int64_t host_read_raw_ticks () noexcept;

template <uint8_t Flags>
[[nodiscard]] inline int64_t
arch_raw_ticks_sync () noexcept
{
  if constexpr (Flags != TICKS_SYNC_NONE)
    {
      ktl::atomic_thread_fence (ktl::memory_order_seq_cst);
    }
  const int64_t ticks = host_read_raw_ticks ();
  if constexpr (Flags != TICKS_SYNC_NONE)
    {
      ktl::atomic_thread_fence (ktl::memory_order_seq_cst);
    }
  return ticks;
}

#endif // TESTS_HOST_ARCH_TIMER_OPS_H
