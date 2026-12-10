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
// Architecture-independent hardware counter and one-shot timer MD contract.

#ifndef LUME_ARCH_TIMER_H
#define LUME_ARCH_TIMER_H

#include <stdint.h>

// Memory-ordering constraints around reading the raw hardware tick counter
// (adapted from Zircon's GetTicksSyncFlag).
inline constexpr uint8_t TICKS_SYNC_NONE = 0;
inline constexpr uint8_t TICKS_SYNC_AFTER_PREV_LOADS = 1u << 0;
inline constexpr uint8_t TICKS_SYNC_AFTER_PREV_STORES = 1u << 1;
inline constexpr uint8_t TICKS_SYNC_BEFORE_NEXT_LOADS = 1u << 2;
inline constexpr uint8_t TICKS_SYNC_BEFORE_NEXT_STORES = 1u << 3;

// Reads the monotonic raw hardware tick counter with explicit memory barriers
// specified by `Flags`.  Must return 0 if invoked before early timer init.
template <uint8_t Flags> [[nodiscard]] int64_t arch_raw_ticks_sync () noexcept;

[[nodiscard]] inline int64_t
arch_raw_ticks () noexcept
{
  return arch_raw_ticks_sync<TICKS_SYNC_NONE> ();
}

// Arms the calling CPU's hardware one-shot timer to fire at `raw_deadline`
// (in raw hardware ticks).  Caller MUST have local hardware IRQs disabled.
void arch_timer_set_oneshot (int64_t raw_deadline) noexcept;

// Masks/stops the calling CPU's hardware one-shot timer (e.g. idle CPU with
// empty timer queue).  Caller MUST have local hardware IRQs disabled.
void arch_timer_stop () noexcept;

// Permanently disables the calling CPU's hardware timer prior to offline halt.
// Caller MUST have local hardware IRQs disabled.
void arch_timer_shutdown () noexcept;

// Returns true iff user mode can safely read the tick counter directly.
[[nodiscard]] bool arch_usermode_can_read_ticks () noexcept;

// Include architecture-specific inline counter reads and driver hooks.
#include <arch/timer_ops.h>

#endif // LUME_ARCH_TIMER_H
