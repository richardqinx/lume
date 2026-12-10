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
// Kernel timelines (MONOTONIC, BOOT, REALTIME), deadlines, and ticks<->ns math.

#ifndef LUME_TIME_H
#define LUME_TIME_H

#include <stdint.h>

#include <ktl/limits.h>
#include <ktl/optional.h>
#include <lib/affine/ratio.h>
#include <lume/arch_timer.h>
#include <lume/assert.h>

using time_ns_t = int64_t;
using duration_ns_t = int64_t;

inline constexpr time_ns_t TIME_INFINITE
    = ktl::numeric_limits<int64_t>::max ();
inline constexpr time_ns_t TIME_INFINITE_PAST
    = ktl::numeric_limits<int64_t>::min ();

inline constexpr duration_ns_t NSEC_PER_USEC = 1'000LL;
inline constexpr duration_ns_t NSEC_PER_MSEC = 1'000'000LL;
inline constexpr duration_ns_t NSEC_PER_SEC = 1'000'000'000LL;

enum class clock_id : uint8_t
{
  MONOTONIC = 0, // Monotonic nanoseconds; paused during system suspend.
  BOOT = 1,      // Monotonic nanoseconds since boot; includes suspend time.
  REALTIME = 2,  // Unix epoch wall-clock time layered over BOOT via seqlock.
};

enum class slack_mode : uint8_t
{
  NONE = 0,
  CENTER = 1,
  EARLY = 2,
  LATE = 3,
};

// Saturating time arithmetic (zero signed-overflow UB).
[[nodiscard]] constexpr time_ns_t
time_add_duration (time_ns_t t, duration_ns_t d) noexcept
{
  time_ns_t out = 0;
  if (__builtin_add_overflow (t, d, &out))
    {
      return (d >= 0) ? TIME_INFINITE : TIME_INFINITE_PAST;
    }
  return out;
}

[[nodiscard]] constexpr time_ns_t
time_sub_duration (time_ns_t t, duration_ns_t d) noexcept
{
  time_ns_t out = 0;
  if (__builtin_sub_overflow (t, d, &out))
    {
      return (d >= 0) ? TIME_INFINITE_PAST : TIME_INFINITE;
    }
  return out;
}

// Timer deadline with optional coalescing slack window [earliest (), latest ()].
struct deadline
{
  time_ns_t when = TIME_INFINITE;
  duration_ns_t slack = 0;
  slack_mode mode = slack_mode::NONE;

  [[nodiscard]] static constexpr deadline
  infinite () noexcept
  {
    return { TIME_INFINITE, 0, slack_mode::NONE };
  }

  [[nodiscard]] static constexpr deadline
  no_slack (time_ns_t when_ns) noexcept
  {
    return { when_ns, 0, slack_mode::NONE };
  }

  [[nodiscard]] static constexpr deadline
  with_slack (time_ns_t when_ns, duration_ns_t slack_ns, slack_mode m) noexcept
  {
    LX_DEBUG_ASSERT (slack_ns >= 0);
    return { when_ns, slack_ns, (slack_ns > 0) ? m : slack_mode::NONE };
  }

  [[nodiscard]] constexpr time_ns_t
  earliest () const noexcept
  {
    if (when == TIME_INFINITE || mode == slack_mode::NONE
        || mode == slack_mode::LATE || slack <= 0)
      {
        return when;
      }
    return time_sub_duration (when, slack);
  }

  [[nodiscard]] constexpr time_ns_t
  latest () const noexcept
  {
    if (when == TIME_INFINITE || mode == slack_mode::NONE
        || mode == slack_mode::EARLY || slack <= 0)
      {
        return when;
      }
    return time_add_duration (when, slack);
  }
};

// Coherent snapshot of MONOTONIC and BOOT timelines from one raw tick read.
struct mono_and_boot_time
{
  time_ns_t mono_ns = 0;
  time_ns_t boot_ns = 0;
};

// Wall-clock Unix timestamp (nsec strictly normalized in [0, NSEC_PER_SEC - 1]).
struct wall_time
{
  int64_t sec = 0;
  int32_t nsec = 0;
};

// Early BSP timebase calibration (called once with local IRQs disabled before
// secondary CPUs start).
void time_init_early (uint64_t freq_hz, int64_t initial_raw_ticks) noexcept;

// High-precision hardware counter frequency and ticks->ns affine ratio.
[[nodiscard]] uint64_t time_ticks_per_second () noexcept;
[[nodiscard]] affine::ratio time_ticks_to_ns_ratio () noexcept;

// Current timeline reads (lock-free, callable from any execution context).
[[nodiscard]] int64_t mono_now_ticks () noexcept;
[[nodiscard]] int64_t boot_now_ticks () noexcept;
[[nodiscard]] time_ns_t mono_now_ns () noexcept;
[[nodiscard]] time_ns_t boot_now_ns () noexcept;
[[nodiscard]] mono_and_boot_time mono_and_boot_now_ns () noexcept;

// Converts a timeline nanosecond deadline to raw hardware ticks (rounded UP so
// hardware timers never fire early).  Returns nullopt if MONOTONIC is paused.
[[nodiscard]] ktl::optional<int64_t>
mono_ns_to_raw_ticks (time_ns_t mono_ns) noexcept;
[[nodiscard]] int64_t boot_ns_to_raw_ticks (time_ns_t boot_ns) noexcept;

// System suspend/resume hooks pausing/resuming MONOTONIC while BOOT continues.
void time_pause_monotonic () noexcept;
void time_unpause_monotonic () noexcept;
[[nodiscard]] bool time_is_monotonic_paused () noexcept;

// Wall-clock (CLOCK_REALTIME) setter (for RTC drivers / clock_settime / NTP)
// and lock-free seqlock reader.
void time_set_realtime (wall_time wt) noexcept;
[[nodiscard]] wall_time time_realtime_now () noexcept;

#endif // LUME_TIME_H
