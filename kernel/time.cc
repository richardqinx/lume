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
// Kernel timekeeping: MONOTONIC/BOOT affine calibration, suspend pause, and
// lock-free seqlock REALTIME wall clock.

#include <lume/time.h>

#include <ktl/atomic.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/spin_lock.h>

namespace
{

constinit affine::ratio g_ticks_to_ns{};
constinit affine::ratio g_ns_to_ticks{};
constinit uint64_t g_ticks_per_second = 0;

// Signed sentinel encoding (adapted from Zircon's mono_ticks_modifier):
//   == TIME_INFINITE_PAST : pause/unpause update in progress; readers retry.
//   >  0                  : MONOTONIC is paused at this exact tick value.
//   <= 0                  : MONOTONIC is running; mono_ticks = raw + modifier.
constinit ktl::atomic<int64_t> g_mono_ticks_modifier{ 0 };
constinit ktl::atomic<int64_t> g_boot_ticks_offset{ 0 };

// Lock-free seqlock for CLOCK_REALTIME layered over BOOT timeline.
// Writers serialize on g_realtime_lock; payload fields are atomic so relaxed
// reads inside the seqlock retry loop are formally race-free in C++23/TSan.
struct realtime_seqlock
{
  irq_spin_lock write_lock;
  ktl::atomic<uint64_t> seq{ 0 };
  ktl::atomic<time_ns_t> boot_base_ns{ 0 };
  ktl::atomic<int64_t> wall_sec{ 0 };
  ktl::atomic<int32_t> wall_nsec{ 0 };
};

constinit realtime_seqlock g_realtime{};

} // namespace

void
time_init_early (uint64_t freq_hz, int64_t initial_raw_ticks) noexcept
{
  LX_ASSERT (arch_irqs_disabled ());
  LX_ASSERT (freq_hz > 0);
  LX_ASSERT (initial_raw_ticks >= 0);

  uint64_t num = static_cast<uint64_t> (NSEC_PER_SEC);
  uint64_t den = freq_hz;
  affine::ratio::reduce (&num, &den);

  // Compress ultra-high prime frequencies (> UINT32_MAX Hz) to fit 32-bit
  // affine::ratio components without losing monotonicity.
  while (num > ktl::numeric_limits<uint32_t>::max ()
         || den > ktl::numeric_limits<uint32_t>::max ())
    {
      num >>= 1;
      den >>= 1;
    }
  LX_ASSERT (num > 0 && den > 0);

  g_ticks_to_ns = affine::ratio (static_cast<uint32_t> (num),
                                 static_cast<uint32_t> (den));
  g_ns_to_ticks = g_ticks_to_ns.inverse ();
  g_ticks_per_second = freq_hz;

  const int64_t offset = -initial_raw_ticks;
  g_boot_ticks_offset.store (offset, ktl::memory_order_release);
  g_mono_ticks_modifier.store (offset, ktl::memory_order_release);
}

uint64_t
time_ticks_per_second () noexcept
{
  return g_ticks_per_second;
}

affine::ratio
time_ticks_to_ns_ratio () noexcept
{
  return g_ticks_to_ns;
}

int64_t
mono_now_ticks () noexcept
{
  while (true)
    {
      const int64_t obs1
          = g_mono_ticks_modifier.load (ktl::memory_order_acquire);
      const int64_t raw
          = arch_raw_ticks_sync<TICKS_SYNC_AFTER_PREV_LOADS
                                | TICKS_SYNC_BEFORE_NEXT_LOADS> ();
      const int64_t obs2
          = g_mono_ticks_modifier.load (ktl::memory_order_acquire);
      if (obs1 == obs2 && obs1 != TIME_INFINITE_PAST)
        {
          if (obs1 > 0) [[unlikely]]
            {
              return obs1;
            }
          return time_add_duration (raw, obs1);
        }
      arch_pause ();
    }
}

int64_t
boot_now_ticks () noexcept
{
  while (true)
    {
      const int64_t off1
          = g_boot_ticks_offset.load (ktl::memory_order_acquire);
      const int64_t raw = arch_raw_ticks ();
      const int64_t off2
          = g_boot_ticks_offset.load (ktl::memory_order_acquire);
      if (off1 == off2)
        {
          return time_add_duration (raw, off1);
        }
      arch_pause ();
    }
}

time_ns_t
mono_now_ns () noexcept
{
  return g_ticks_to_ns.scale (mono_now_ticks ());
}

time_ns_t
boot_now_ns () noexcept
{
  return g_ticks_to_ns.scale (boot_now_ticks ());
}

mono_and_boot_time
mono_and_boot_now_ns () noexcept
{
  while (true)
    {
      const int64_t boot_off1
          = g_boot_ticks_offset.load (ktl::memory_order_acquire);
      const int64_t mono_obs1
          = g_mono_ticks_modifier.load (ktl::memory_order_acquire);
      const int64_t raw
          = arch_raw_ticks_sync<TICKS_SYNC_AFTER_PREV_LOADS
                                | TICKS_SYNC_BEFORE_NEXT_LOADS> ();
      const int64_t boot_off2
          = g_boot_ticks_offset.load (ktl::memory_order_acquire);
      const int64_t mono_obs2
          = g_mono_ticks_modifier.load (ktl::memory_order_acquire);

      if (boot_off1 == boot_off2 && mono_obs1 == mono_obs2
          && mono_obs1 != TIME_INFINITE_PAST)
        {
          const int64_t mono_ticks = (mono_obs1 > 0)
                                         ? mono_obs1
                                         : time_add_duration (raw, mono_obs1);
          const int64_t boot_ticks = time_add_duration (raw, boot_off1);
          return { g_ticks_to_ns.scale (mono_ticks),
                   g_ticks_to_ns.scale (boot_ticks) };
        }
      arch_pause ();
    }
}

ktl::optional<int64_t>
mono_ns_to_raw_ticks (time_ns_t mono_ns) noexcept
{
  if (mono_ns == TIME_INFINITE)
    {
      return TIME_INFINITE;
    }
  const int64_t mod = g_mono_ticks_modifier.load (ktl::memory_order_acquire);
  if (mod > 0 || mod == TIME_INFINITE_PAST)
    {
      return ktl::nullopt;
    }
  const int64_t mono_ticks
      = g_ns_to_ticks.scale<affine::ratio::round::UP> (mono_ns);
  return time_sub_duration (mono_ticks, mod);
}

int64_t
boot_ns_to_raw_ticks (time_ns_t boot_ns) noexcept
{
  if (boot_ns == TIME_INFINITE)
    {
      return TIME_INFINITE;
    }
  const int64_t off = g_boot_ticks_offset.load (ktl::memory_order_acquire);
  const int64_t boot_ticks
      = g_ns_to_ticks.scale<affine::ratio::round::UP> (boot_ns);
  return time_sub_duration (boot_ticks, off);
}

void
time_pause_monotonic () noexcept
{
  const int64_t mod = g_mono_ticks_modifier.load (ktl::memory_order_acquire);
  LX_ASSERT (mod != TIME_INFINITE_PAST && mod <= 0);

  g_mono_ticks_modifier.store (TIME_INFINITE_PAST, ktl::memory_order_release);
  const int64_t raw = arch_raw_ticks_sync<TICKS_SYNC_AFTER_PREV_LOADS
                                          | TICKS_SYNC_AFTER_PREV_STORES> ();
  const int64_t paused = time_add_duration (raw, mod);
  // Ensure positive sentinel even if paused at tick 0 right after early init.
  const int64_t stored = (paused > 0) ? paused : 1;
  g_mono_ticks_modifier.store (stored, ktl::memory_order_release);
}

void
time_unpause_monotonic () noexcept
{
  const int64_t paused
      = g_mono_ticks_modifier.load (ktl::memory_order_acquire);
  LX_ASSERT (paused > 0);

  g_mono_ticks_modifier.store (TIME_INFINITE_PAST, ktl::memory_order_release);
  const int64_t raw = arch_raw_ticks_sync<TICKS_SYNC_AFTER_PREV_LOADS
                                          | TICKS_SYNC_AFTER_PREV_STORES> ();
  const int64_t new_offset = (paused <= raw) ? (paused - raw) : 0;
  g_mono_ticks_modifier.store (new_offset, ktl::memory_order_release);
}

bool
time_is_monotonic_paused () noexcept
{
  return g_mono_ticks_modifier.load (ktl::memory_order_acquire) > 0;
}

void
time_set_realtime (wall_time wt) noexcept
{
  LX_ASSERT (wt.nsec >= 0 && wt.nsec < NSEC_PER_SEC);

  irq_spin_lock_guard guard (&g_realtime.write_lock);
  const time_ns_t base_boot = boot_now_ns ();

  const uint64_t s = g_realtime.seq.load (ktl::memory_order_relaxed);
  g_realtime.seq.store (s + 1, ktl::memory_order_relaxed);
  ktl::atomic_thread_fence (ktl::memory_order_release);

  g_realtime.boot_base_ns.store (base_boot, ktl::memory_order_relaxed);
  g_realtime.wall_sec.store (wt.sec, ktl::memory_order_relaxed);
  g_realtime.wall_nsec.store (wt.nsec, ktl::memory_order_relaxed);

  g_realtime.seq.store (s + 2, ktl::memory_order_release);
}

wall_time
time_realtime_now () noexcept
{
  while (true)
    {
      const uint64_t s1 = g_realtime.seq.load (ktl::memory_order_acquire);
      if ((s1 & 1u) != 0)
        {
          arch_pause ();
          continue;
        }

      const time_ns_t base_boot
          = g_realtime.boot_base_ns.load (ktl::memory_order_relaxed);
      const int64_t base_sec
          = g_realtime.wall_sec.load (ktl::memory_order_relaxed);
      const int32_t base_nsec
          = g_realtime.wall_nsec.load (ktl::memory_order_relaxed);
      const time_ns_t now_boot = boot_now_ns ();

      ktl::atomic_thread_fence (ktl::memory_order_acquire);
      const uint64_t s2 = g_realtime.seq.load (ktl::memory_order_relaxed);
      if (s1 == s2)
        {
          const int64_t delta = now_boot - base_boot;
          int64_t sec = base_sec + (delta / NSEC_PER_SEC);
          int64_t nsec
              = static_cast<int64_t> (base_nsec) + (delta % NSEC_PER_SEC);
          if (nsec >= NSEC_PER_SEC)
            {
              sec++;
              nsec -= NSEC_PER_SEC;
            }
          else if (nsec < 0)
            {
              sec--;
              nsec += NSEC_PER_SEC;
            }
          return { sec, static_cast<int32_t> (nsec) };
        }
      arch_pause ();
    }
}
