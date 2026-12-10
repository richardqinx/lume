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
// Host timer hardware simulator supporting both deterministic virtual ticks
// and real CLOCK_MONOTONIC time.

#ifndef TESTS_HOST_TIMER_HOST_H
#define TESTS_HOST_TIMER_HOST_H

#include <stdint.h>

#include <lume/cpu_set.h>

// Switches between deterministic virtual tick counter and real
// clock_gettime (CLOCK_MONOTONIC) nanoseconds.
void host_timer_use_virtual_clock (int64_t initial_ticks) noexcept;
void host_timer_use_real_clock () noexcept;

// Advances or sets virtual raw ticks (valid in virtual clock mode).
void host_timer_set_virtual_ticks (int64_t ticks) noexcept;
void host_timer_advance_virtual_ticks (int64_t delta) noexcept;

// Diagnostics inspecting per-CPU simulated hardware comparator state.
[[nodiscard]] int64_t host_timer_hw_deadline (cpu_id_t cid) noexcept;
[[nodiscard]] bool host_timer_hw_armed (cpu_id_t cid) noexcept;
[[nodiscard]] uint64_t host_timer_hw_set_count (cpu_id_t cid) noexcept;
[[nodiscard]] uint64_t host_timer_hw_stop_count (cpu_id_t cid) noexcept;
[[nodiscard]] uint64_t host_timer_hw_shutdown_count (cpu_id_t cid) noexcept;
void host_timer_reset_hw_stats (cpu_id_t cid) noexcept;

// Simulates a hardware timer interrupt firing on the calling CPU.
void host_timer_fire_irq_on_current_cpu () noexcept;

#endif // TESTS_HOST_TIMER_HOST_H
