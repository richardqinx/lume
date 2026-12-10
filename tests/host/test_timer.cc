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
// Host concurrency, precision, slack-coalescing, ABBA try_lock_or_cancel,
// THREAD-mode ktimer, and concurrent offline-migration tests for Lume's
// timekeeping and high-resolution one-shot timer subsystem.

#include "arch_host.h"
#include "timer_host.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lume/context.h>
#include <lume/cpu_local.h>
#include <lume/spin_lock.h>
#include <lume/task.h>
#include <lume/time.h>
#include <lume/timer.h>

extern atomic_cpu_set g_online_cpus;

struct runqueue
{
  uint32_t id = 0;
};
struct tlb_shootdown_slot
{
  uint32_t id = 0;
};
struct cpu_asid_state
{
  uint32_t id = 0;
};
struct per_cpu_slab_cache
{
  uint32_t id = 0;
};

namespace
{

constexpr size_t TEST_CPUS = MAX_CPUS < 3 ? MAX_CPUS : 3;

void
check (bool cond, const char *msg)
{
  if (!cond)
    {
      fprintf (stderr, "TEST FAILED: %s\n", msg);
      exit (1);
    }
}

struct cpu_bundle
{
  task_struct task{};
  timer_queue tq{};
  runqueue rq{};
  tlb_shootdown_slot tlb{};
  cpu_asid_state asid{};
  per_cpu_slab_cache slab{};
};

ktl::array<cpu_bundle, TEST_CPUS> g_bundles{};

// Observers for strong overrides of weak contract hooks.
ktl::atomic<uint32_t> g_preempt_ticks{ 0 };
ktl::atomic<time_ns_t> g_last_preempt_now{ 0 };
ktl::atomic<time_ns_t> g_rearm_preempt_next{ TIME_INFINITE };

ktl::array<ktl::atomic<uint32_t>, TEST_CPUS> g_ktimer_wakes{};
ktl::atomic<uint32_t> g_cancel_done_notifies{ 0 };

} // namespace

void
sched_timer_tick_hard_irq (time_ns_t now_mono_ns) noexcept
{
  g_last_preempt_now.store (now_mono_ns, ktl::memory_order_release);
  g_preempt_ticks.fetch_add (1, ktl::memory_order_acq_rel);
  const time_ns_t rearm = g_rearm_preempt_next.exchange (
      TIME_INFINITE, ktl::memory_order_acq_rel);
  if (rearm != TIME_INFINITE)
    {
      timer_preempt_reset (rearm);
    }
}

void
timer_wake_ktimer_thread (cpu_id_t cpu_id) noexcept
{
  if (cpu_id < TEST_CPUS)
    {
      g_ktimer_wakes[cpu_id].fetch_add (1, ktl::memory_order_acq_rel);
    }
}

void
timer_notify_thread_cancel_done (timer_queue *) noexcept
{
  g_cancel_done_notifies.fetch_add (1, ktl::memory_order_acq_rel);
}

namespace
{

void
setup_cpus ()
{
  cpu_init_boot ();
  for (size_t i = 0; i < TEST_CPUS; ++i)
    {
      const auto cid = static_cast<cpu_id_t> (i);
      g_bundles[i].task.tid = i + 1;
      g_bundles[i].task.kind = task_kind::KERNEL;
      g_bundles[i].task.state = task_state::RUNNING;
      g_bundles[i].task.preempt_count = 0;

      timer_init_queue (&g_bundles[i].tq, cid);
      timer_set_accepting (&g_bundles[i].tq, true);

      cpu_subsystems subs{ &g_bundles[i].task, &g_bundles[i].rq,
                           &g_bundles[i].tlb,  &g_bundles[i].tq,
                           &g_bundles[i].asid, &g_bundles[i].slab };
      cpu_local *cpu = (i == 0) ? cpu_by_id (0) : cpu_register_ap (subs);
      if (i == 0)
        {
          cpu_publish_registered (cpu, subs);
        }

      g_bundles[i].task.curr_cpu.store (cid, ktl::memory_order_release);
      cpu->current_task.store (&g_bundles[i].task, ktl::memory_order_release);
      cpu->state.store (cpu_state::ONLINE, ktl::memory_order_release);
      g_online_cpus.set_bit (cid, ktl::memory_order_release);
    }
}

// ---- Suite 1: Timelines, >4.29GHz ratio, pause/unpause, REALTIME seqlock ----

struct realtime_stress_ctx
{
  ktl::atomic<bool> ready{ false };
  ktl::atomic<bool> stop{ false };
  ktl::atomic<uint64_t> reads{ 0 };
};

[[maybe_unused]] void *
realtime_reader_worker (void *arg)
{
  auto *ctx = static_cast<realtime_stress_ctx *> (arg);
  arch_set_cur_cpu (cpu_by_id (1));
  host_enable_irqs ();
  ctx->ready.store (true, ktl::memory_order_release);

  wall_time prev = time_realtime_now ();
  while (!ctx->stop.load (ktl::memory_order_acquire))
    {
      const wall_time cur = time_realtime_now ();
      check (cur.nsec >= 0 && cur.nsec < NSEC_PER_SEC,
             "realtime nsec normalized");
      check (cur.sec > prev.sec
                 || (cur.sec == prev.sec && cur.nsec >= prev.nsec),
             "realtime monotonic across seqlock updates");
      prev = cur;
      ctx->reads.fetch_add (1, ktl::memory_order_relaxed);
    }
  return nullptr;
}

void
test_time_timelines_and_calibration ()
{
  // 1a. Saturating deadline arithmetic (zero signed overflow UB).
  constexpr deadline d_inf = deadline::infinite ();
  static_assert (d_inf.earliest () == TIME_INFINITE);
  static_assert (d_inf.latest () == TIME_INFINITE);
  constexpr deadline d_late
      = deadline::with_slack (TIME_INFINITE - 5, 100, slack_mode::LATE);
  static_assert (d_late.earliest () == TIME_INFINITE - 5);
  static_assert (d_late.latest () == TIME_INFINITE);
  constexpr deadline d_early
      = deadline::with_slack (TIME_INFINITE_PAST + 5, 100, slack_mode::EARLY);
  static_assert (d_early.earliest () == TIME_INFINITE_PAST);
  static_assert (d_early.latest () == TIME_INFINITE_PAST + 5);

  // 1b. Prime frequency > UINT32_MAX Hz (~5.0 GHz) compresses cleanly without
  // overflow.
  host_timer_use_virtual_clock (10'000'000'000LL);
  time_init_early (5'000'000'003ULL, arch_raw_ticks ());
  check (time_ticks_per_second () == 5'000'000'003ULL, "5GHz freq recorded");
  host_timer_advance_virtual_ticks (5'000'000'003LL);
  const time_ns_t one_sec = mono_now_ns ();
  check (one_sec >= 999'999'000LL && one_sec <= 1'000'001'000LL,
         "5GHz prime scaling accurate within 1us");

  // 1c. Standard 10 MHz RISC-V timebase (1 tick == 100 ns).
  host_timer_use_virtual_clock (50'000);
  time_init_early (10'000'000ULL, arch_raw_ticks ());
  check (mono_now_ns () == 0 && boot_now_ns () == 0,
         "timelines start at 0 ns");

  host_timer_advance_virtual_ticks (1'000); // +100 us = 100,000 ns
  const mono_and_boot_time mb1 = mono_and_boot_now_ns ();
  check (mb1.mono_ns == 100'000 && mb1.boot_ns == 100'000,
         "10MHz ticks -> ns exact");

  // Verify round::UP in mono_ns_to_raw_ticks: 100,001 ns -> 1001 mono ticks ->
  // 51,001 raw ticks (never fires early at 51,000!).
  const auto raw_up = mono_ns_to_raw_ticks (100'001);
  check (raw_up.has_value () && *raw_up == 51'001,
         "mono_ns_to_raw_ticks rounds UP");
  check (boot_ns_to_raw_ticks (100'001) == 51'001,
         "boot_ns_to_raw_ticks rounds UP");

  // 1d. Suspend pause/unpause: MONOTONIC freezes while BOOT keeps advancing.
  time_pause_monotonic ();
  check (time_is_monotonic_paused (), "monotonic paused");
  check (!mono_ns_to_raw_ticks (200'000).has_value (),
         "mono_ns_to_raw_ticks returns nullopt while paused");

  host_timer_advance_virtual_ticks (5'000); // +500 us while suspended
  const mono_and_boot_time mb_paused = mono_and_boot_now_ns ();
  check (mb_paused.mono_ns == 100'000, "MONOTONIC frozen during suspend");
  check (mb_paused.boot_ns == 600'000, "BOOT kept ticking during suspend");

  time_unpause_monotonic ();
  check (!time_is_monotonic_paused (), "monotonic resumed");
  host_timer_advance_virtual_ticks (2'000); // +200 us after resume
  const mono_and_boot_time mb_resumed = mono_and_boot_now_ns ();
  check (mb_resumed.mono_ns == 300'000, "MONOTONIC resumed without jump");
  check (mb_resumed.boot_ns == 800'000, "BOOT total == 800 us");

  // Enable IRQs on CPU 0 now that early init is complete.
  host_enable_irqs ();

  // 1e. CLOCK_REALTIME seqlock concurrency & normalization.
  time_set_realtime ({ 1'700'000'000, 900'000'000 });
  host_timer_advance_virtual_ticks (
      2'000'000); // +200 ms -> crosses 1s boundary
  const wall_time wt = time_realtime_now ();
  check (wt.sec == 1'700'000'001 && wt.nsec == 100'000'000,
         "REALTIME carries across second boundary");

  if constexpr (TEST_CPUS >= 2)
    {
      realtime_stress_ctx ctx;
      pthread_t tid{};
      check (pthread_create (&tid, nullptr, realtime_reader_worker, &ctx) == 0,
             "pthread_create realtime_reader_worker");
      while (!ctx.ready.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }
      for (int i = 1; i <= 500; ++i)
        {
          host_timer_advance_virtual_ticks (100);
          const auto nsec = static_cast<int32_t> (
              (static_cast<int64_t> (i) * 1000) % NSEC_PER_SEC);
          time_set_realtime ({ 1'700'000'002 + i, nsec });
        }
      ctx.stop.store (true, ktl::memory_order_release);
      pthread_join (tid, nullptr);
      check (ctx.reads.load (ktl::memory_order_relaxed) > 0,
             "concurrent realtime reader ran");
    }
}

// ---- Suite 2: WAVL ordering, duplicate deadlines, and Slack Coalescing ----

struct order_log
{
  static constexpr size_t CAP = 64;
  ktl::array<time_ns_t, CAP> fired_times{};
  size_t count = 0;
};

void
order_cb (timer *t, time_ns_t, void *arg) noexcept
{
  auto *log = static_cast<order_log *> (arg);
  check (log->count < order_log::CAP, "order log within capacity");
  log->fired_times[log->count++] = t->scheduled_ns ();
}

void
noop_cb (timer *, time_ns_t, void *) noexcept
{
}

void
test_wavl_ordering_and_slack_coalescing ()
{
  // Re-initialize clean 1 MHz virtual clock (1 tick == 1000 ns) with IRQs off.
  {
    const arch_irq_state_t st = arch_irq_save ();
    host_timer_use_virtual_clock (0);
    time_init_early (1'000'000ULL, 0);
    arch_irq_restore (st);
  }
  host_timer_reset_hw_stats (0);

  // 2a. Insert 64 timers with shuffled + duplicate deadlines; verify strict
  // non-decreasing firing order and hw timer stop when drained.
  constexpr size_t n = 64;
  ktl::array<timer, n> timers;
  order_log log;
  for (size_t i = 0; i < n; ++i)
    {
      // Mix order and create intentional duplicate timestamps.
      const time_ns_t when
          = static_cast<time_ns_t> (((i * 37) % 16) + 1) * NSEC_PER_MSEC;
      timers[i].set_oneshot (when, order_cb, &log);
    }

  check (host_timer_hw_armed (0), "hw timer armed after inserts");
  check (host_timer_hw_deadline (0) == 1'000, "hw deadline == earliest 1ms");

  // Advance in steps up to 20 ms, firing hardware IRQ each step.
  for (int ms = 1; ms <= 20; ++ms)
    {
      host_timer_set_virtual_ticks (static_cast<int64_t> (ms) * 1'000);
      host_timer_fire_irq_on_current_cpu ();
    }

  check (log.count == n, "all 64 timers fired");
  for (size_t i = 1; i < n; ++i)
    {
      check (log.fired_times[i] >= log.fired_times[i - 1],
             "WAVL fired timers in non-decreasing deadline order");
    }
  check (!host_timer_hw_armed (0), "hw timer stopped once queue drained");

  // 2b. Slack coalescing across LATE, EARLY, CENTER, and tie-breaking.
  timer anchor1;
  timer anchor2;
  timer t_late;
  timer t_early;
  timer t_center_tie;
  timer t_center_left;

  anchor1.set_oneshot (100 * NSEC_PER_MSEC, noop_cb, nullptr);
  anchor2.set_oneshot (200 * NSEC_PER_MSEC, noop_cb, nullptr);

  // LATE: ideal 90ms + 15ms slack -> coalesces to anchor1 (100ms).
  t_late.set (deadline::with_slack (90 * NSEC_PER_MSEC, 15 * NSEC_PER_MSEC,
                                    slack_mode::LATE),
              noop_cb, nullptr);
  check (t_late.scheduled_ns () == 100 * NSEC_PER_MSEC
             && t_late.slack_applied_ns () == 10 * NSEC_PER_MSEC,
         "LATE slack coalesced to 100ms");

  // EARLY: ideal 110ms - 15ms slack -> coalesces to anchor1 (100ms).
  t_early.set (deadline::with_slack (110 * NSEC_PER_MSEC, 15 * NSEC_PER_MSEC,
                                     slack_mode::EARLY),
               noop_cb, nullptr);
  check (t_early.scheduled_ns () == 100 * NSEC_PER_MSEC
             && t_early.slack_applied_ns () == -10 * NSEC_PER_MSEC,
         "EARLY slack coalesced to 100ms");

  // CENTER exact tie (150ms, slack 60ms between 100ms and 200ms) -> prefers
  // late (200ms).
  t_center_tie.set (deadline::with_slack (150 * NSEC_PER_MSEC,
                                          60 * NSEC_PER_MSEC,
                                          slack_mode::CENTER),
                    noop_cb, nullptr);
  check (t_center_tie.scheduled_ns () == 200 * NSEC_PER_MSEC,
         "CENTER tie prefers late anchor (200ms)");

  // CENTER closer to left (130ms, slack 80ms between 100ms and 200ms) -> 100ms.
  t_center_left.set (deadline::with_slack (130 * NSEC_PER_MSEC,
                                           80 * NSEC_PER_MSEC,
                                           slack_mode::CENTER),
                     noop_cb, nullptr);
  check (t_center_left.scheduled_ns () == 100 * NSEC_PER_MSEC,
         "CENTER picks closer left anchor (100ms)");

  check (t_late.cancel () && t_early.cancel () && t_center_tie.cancel ()
             && t_center_left.cancel () && anchor1.cancel ()
             && anchor2.cancel (),
         "all slack test timers canceled cleanly");
  check (!host_timer_hw_armed (0),
         "hw timer stopped after head cancellations");
}

// ---- Suite 3: Scheduler preemption timer bypass ----

void
test_preempt_timer_bypass ()
{
  {
    const arch_irq_state_t st = arch_irq_save ();
    host_timer_use_virtual_clock (0);
    time_init_early (1'000'000ULL, 0);
    timer_preempt_reset (TIME_INFINITE);
    timer_reprogram_local_hw ();
    arch_irq_restore (st);
  }
  g_preempt_ticks.store (0, ktl::memory_order_release);

  // Set general timer at 50ms and preemption timer at 10ms.
  timer gen_t;
  bool gen_fired = false;
  gen_t.set_oneshot (
      50 * NSEC_PER_MSEC, [] (timer *, time_ns_t, void *arg) noexcept
        { *static_cast<bool *> (arg) = true; }, &gen_fired);
  check (host_timer_hw_deadline (0) == 50'000, "hw deadline at 50ms");

  {
    const arch_irq_state_t st = arch_irq_save ();
    timer_preempt_reset (10 * NSEC_PER_MSEC);
    check (timer_preempt_armed (), "preempt timer armed");
    arch_irq_restore (st);
  }
  check (host_timer_hw_deadline (0) == 10'000,
         "preempt bypass advanced hw deadline to 10ms");

  // Ask hook to re-arm preempt timer to 25ms when 10ms fires.
  g_rearm_preempt_next.store (25 * NSEC_PER_MSEC, ktl::memory_order_release);
  host_timer_set_virtual_ticks (10'000);
  host_timer_fire_irq_on_current_cpu ();

  check (g_preempt_ticks.load (ktl::memory_order_acquire) == 1,
         "sched_timer_tick_hard_irq invoked");
  check (g_last_preempt_now.load (ktl::memory_order_acquire)
             == 10 * NSEC_PER_MSEC,
         "sched_timer_tick_hard_irq saw 10ms");
  check (!gen_fired, "50ms general timer not yet fired");
  check (host_timer_hw_deadline (0) == 25'000,
         "hw reprogrammed to re-armed 25ms preempt deadline");

  // Fire at 25ms -> preempt fires again, hw reprograms to 50ms general timer.
  host_timer_set_virtual_ticks (25'000);
  host_timer_fire_irq_on_current_cpu ();
  check (g_preempt_ticks.load (ktl::memory_order_acquire) == 2,
         "second preempt tick fired");
  check (host_timer_hw_deadline (0) == 50'000,
         "hw fell back to 50ms general timer");

  // Cancel general timer -> hw stops cleanly.
  check (gen_t.cancel (), "canceled general timer");
  check (!host_timer_hw_armed (0), "hw timer stopped");
}

// ---- Suite 4: Concurrent cancel + try_lock_or_cancel ABBA deadlock test ----

struct abba_shared
{
  irq_spin_lock ilock;
  uint64_t icount TA_GUARDED (ilock) = 0;

  spin_lock slock;
  uint64_t scount TA_GUARDED (slock) = 0;

  ktl::atomic<bool> stop{ false };
  ktl::atomic<bool> ready{ false };
};

[[maybe_unused]] void
abba_irq_lock_cb (timer *t, time_ns_t, void *arg) noexcept
{
  auto *sh = static_cast<abba_shared *> (arg);
  arch_irq_state_t st = 0;
  if (t->try_lock_or_cancel (sh->ilock, st))
    {
      sh->icount++;
      sh->ilock.release (st);
    }
}

[[maybe_unused]] void
abba_spin_lock_cb (timer *t, time_ns_t, void *arg) noexcept
{
  auto *sh = static_cast<abba_shared *> (arg);
  if (t->try_lock_or_cancel (sh->slock))
    {
      sh->scount++;
      sh->slock.release ();
    }
}

[[maybe_unused]] void *
abba_ticker_worker (void *arg)
{
  auto *sh = static_cast<abba_shared *> (arg);
  arch_set_cur_cpu (cpu_by_id (1));
  host_enable_irqs ();
  timer_queue *tq1 = cpu_by_id (1)->timer_q;
  sh->ready.store (true, ktl::memory_order_release);

  while (!sh->stop.load (ktl::memory_order_acquire))
    {
      host_timer_fire_irq_on_current_cpu ();
      (void)timer_thread_drain_expired (tq1);
      arch_pause ();
    }
  return nullptr;
}

void
test_concurrent_cancel_and_try_lock_or_cancel ()
{
  {
    const arch_irq_state_t st = arch_irq_save ();
    host_timer_use_virtual_clock (1'000'000);
    time_init_early (1'000'000ULL, 0);
    arch_irq_restore (st);
  }

  // 4a. Self-cancel and self-rearm inside callback on CPU 0.
  {
    timer self_t;
    int runs = 0;
    self_t.set_oneshot (
        1000,
        [] (timer *t, time_ns_t, void *arg) noexcept
          {
            int *cnt = static_cast<int *> (arg);
            (*cnt)++;
            if (*cnt == 1)
              {
                // Self-rearm to next instant.
                t->set_oneshot (
                    2000,
                    [] (timer *t2, time_ns_t, void *a2) noexcept
                      {
                        (*static_cast<int *> (a2))++;
                        // Self-cancel inside own callback must not
                        // deadlock and must return false.
                        check (!t2->cancel (), "self-cancel returns false");
                      },
                    arg);
              }
          },
        &runs);
    host_timer_fire_irq_on_current_cpu ();
    host_timer_fire_irq_on_current_cpu ();
    check (runs == 2, "self-rearm and self-cancel both executed cleanly");
  }

  if constexpr (TEST_CPUS >= 2)
    {
      // 4b. Cross-CPU ABBA stress: CPU 0 holds ilock/slock while canceling a
      // timer whose callback on CPU 1 tries try_lock_or_cancel (ilock/slock).
      abba_shared sh;
      pthread_t ticker_tid{};
      check (pthread_create (&ticker_tid, nullptr, abba_ticker_worker, &sh)
                 == 0,
             "pthread_create abba_ticker_worker");
      while (!sh.ready.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }

      // Temporarily disallow CPU 0 accepting_timers so timers arm onto CPU 1.
      timer_set_accepting (&g_bundles[0].tq, false);

      for (int i = 0; i < 400; ++i)
        {
          // Immediate deadline so CPU 1's ticker races directly with cancel ().
          timer t_irq (clock_id::MONOTONIC, timer_mode::HARD_IRQ);
          t_irq.set_oneshot (1, abba_irq_lock_cb, &sh);
          {
            irq_spin_lock_guard guard (&sh.ilock);
            (void)t_irq.cancel ();
          }
          // Destroy t_irq immediately on scope exit: verifies cancel () waited
          // for any in-flight HARD_IRQ callback before returning (TSan+ASan).
        }

      for (int i = 0; i < 400; ++i)
        {
          timer t_spin (clock_id::MONOTONIC, timer_mode::THREAD);
          t_spin.set_oneshot (1, abba_spin_lock_cb, &sh);
          sh.slock.acquire ();
          // Non-blocking for THREAD: signals m_canceling without spinning
          // under slock so try_lock_or_cancel (slock) aborts deadlock-free.
          (void)t_spin.cancel ();
          sh.slock.release ();
          // Outside slock, wait for any in-flight THREAD callback before dtor.
          (void)t_spin.cancel_sync ();
        }

      sh.stop.store (true, ktl::memory_order_release);
      pthread_join (ticker_tid, nullptr);
      timer_set_accepting (&g_bundles[0].tq, true);
    }
}

// ---- Suite 5: timer_mode::THREAD + ktimer drain + cancel_sync () ----

struct thread_cancel_ctx
{
  timer *t = nullptr;
  ktl::atomic<bool> in_cb{ false };
  ktl::atomic<bool> release_cb{ false };
  int plain_side_effect = 0; // Non-atomic: proves happens-before under TSan!
};

[[maybe_unused]] void
slow_thread_cb (timer *, time_ns_t, void *arg) noexcept
{
  auto *ctx = static_cast<thread_cancel_ctx *> (arg);
  check (can_sleep (), "THREAD timer callback runs in THREAD context");
  ctx->in_cb.store (true, ktl::memory_order_release);
  while (!ctx->release_cb.load (ktl::memory_order_acquire))
    {
      arch_pause ();
    }
  ctx->plain_side_effect = 42;
}

[[maybe_unused]] void *
ktimer_worker (void *arg)
{
  auto *tq = static_cast<timer_queue *> (arg);
  arch_set_cur_cpu (cpu_by_id (tq->cpu_id));
  host_enable_irqs ();

  while (timer_thread_drain_expired (tq) == 0)
    {
      arch_pause ();
    }
  return nullptr;
}

void
test_thread_mode_ktimer_and_cancel_sync ()
{
  {
    const arch_irq_state_t st = arch_irq_save ();
    host_timer_use_virtual_clock (10'000);
    time_init_early (1'000'000ULL, 0);
    arch_irq_restore (st);
  }
  g_ktimer_wakes[0].store (0, ktl::memory_order_release);

  // 5a. Cancel a THREAD timer AFTER hard-IRQ moved it to expired_thread_list
  // but BEFORE ktimer drains it -> must succeed (return true) and never run!
  {
    timer t_pending (clock_id::MONOTONIC, timer_mode::THREAD);
    bool ran = false;
    t_pending.set_oneshot (
        1000, [] (timer *, time_ns_t, void *arg) noexcept
          { *static_cast<bool *> (arg) = true; }, &ran);
    host_timer_fire_irq_on_current_cpu ();
    check (g_ktimer_wakes[0].load (ktl::memory_order_acquire) >= 1,
           "hard IRQ woke ktimer thread");
    check (t_pending.cancel (),
           "canceling expired-but-undrained THREAD timer returns true");
    check (timer_thread_drain_expired (&g_bundles[0].tq) == 0 && !ran,
           "canceled THREAD timer did not execute");
  }

  if constexpr (TEST_CPUS >= 2)
    {
      // 5b. cancel_sync () waits for in-flight THREAD callback on CPU 1's
      // ktimer and establishes strict happens-before for plain_side_effect.
      timer_set_accepting (&g_bundles[0].tq, false);
      thread_cancel_ctx ctx;
      timer t_run (clock_id::MONOTONIC, timer_mode::THREAD);
      ctx.t = &t_run;
      t_run.set_oneshot (1000, slow_thread_cb, &ctx);

      // Move timer into CPU 1's expired_thread_list from CPU 1's thread, then
      // run ktimer_worker on CPU 1.
      pthread_t kt_tid{};
      check (pthread_create (
                 &kt_tid, nullptr,
                 [] (void *arg) -> void *
                   {
                     auto *tq1 = static_cast<timer_queue *> (arg);
                     arch_set_cur_cpu (cpu_by_id (1));
                     host_enable_irqs ();
                     host_timer_fire_irq_on_current_cpu ();
                     (void)timer_thread_drain_expired (tq1);
                     return nullptr;
                   },
                 &g_bundles[1].tq)
                 == 0,
             "pthread_create ktimer worker on cpu 1");

      while (!ctx.in_cb.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }

      // Spawn helper to unblock slow_thread_cb shortly after cancel_sync ()
      // enters.
      pthread_t releaser{};
      check (pthread_create (
                 &releaser, nullptr,
                 [] (void *arg) -> void *
                   {
                     auto *c = static_cast<thread_cancel_ctx *> (arg);
                     for (int i = 0; i < 200; ++i)
                       {
                         arch_pause ();
                       }
                     c->release_cb.store (true, ktl::memory_order_release);
                     return nullptr;
                   },
                 &ctx)
                 == 0,
             "pthread_create releaser");

      const bool canceled_before = t_run.cancel_sync ();
      check (!canceled_before, "cancel_sync returns false when callback ran");
      check (ctx.plain_side_effect == 42,
             "cancel_sync established happens-before with THREAD callback");

      pthread_join (releaser, nullptr);
      pthread_join (kt_tid, nullptr);
      timer_set_accepting (&g_bundles[0].tq, true);
    }
}

// ---- Suite 6: Concurrent offline drain + simultaneous cross-CPU cancel ----

struct drain_ctx
{
  cpu_id_t cid;
  ktl::atomic<uint32_t> *ready;
  ktl::atomic<bool> *go;
};

[[maybe_unused]] void *
drain_tq_worker (void *arg)
{
  auto *d = static_cast<drain_ctx *> (arg);
  arch_set_cur_cpu (cpu_by_id (d->cid));
  host_enable_irqs ();

  d->ready->fetch_add (1, ktl::memory_order_release);
  while (!d->go->load (ktl::memory_order_acquire))
    {
      arch_pause ();
    }
  timer_drain_offline_cpu (&g_bundles[d->cid].tq);
  return nullptr;
}

void
test_concurrent_offline_drain_and_cross_cpu_cancel ()
{
  if constexpr (TEST_CPUS >= 3)
    {
      {
        const arch_irq_state_t st = arch_irq_save ();
        host_timer_use_virtual_clock (0);
        time_init_early (1'000'000ULL, 0);
        arch_irq_restore (st);
      }

      constexpr size_t per_cpu = 12;
      ktl::array<timer, per_cpu> mono1;
      ktl::array<timer, per_cpu> mono2;
      timer boot1 (clock_id::BOOT, timer_mode::HARD_IRQ);
      timer boot2 (clock_id::BOOT, timer_mode::HARD_IRQ);

      // Arm timers specifically on CPU 1 and CPU 2.
      timer_set_accepting (&g_bundles[0].tq, false);
      timer_set_accepting (&g_bundles[1].tq, true);
      timer_set_accepting (&g_bundles[2].tq, false);
      for (size_t i = 0; i < per_cpu; ++i)
        {
          mono1[i].set_oneshot (static_cast<time_ns_t> (i + 1) * NSEC_PER_MSEC,
                                noop_cb, nullptr);
        }
      boot1.set_oneshot (50 * NSEC_PER_MSEC, noop_cb, nullptr);

      timer_set_accepting (&g_bundles[1].tq, false);
      timer_set_accepting (&g_bundles[2].tq, true);
      for (size_t i = 0; i < per_cpu; ++i)
        {
          mono2[i].set_oneshot (static_cast<time_ns_t> (i + 20)
                                    * NSEC_PER_MSEC,
                                noop_cb, nullptr);
        }
      boot2.set_oneshot (60 * NSEC_PER_MSEC, noop_cb, nullptr);

      // Re-open all 3 CPUs before concurrent drain of CPU 1 and CPU 2 into
      // CPU 0.
      timer_set_accepting (&g_bundles[0].tq, true);
      timer_set_accepting (&g_bundles[1].tq, true);
      timer_set_accepting (&g_bundles[2].tq, true);

      ktl::atomic<uint32_t> ready{ 0 };
      ktl::atomic<bool> go{ false };
      drain_ctx d1{ 1, &ready, &go };
      drain_ctx d2{ 2, &ready, &go };
      pthread_t t1{};
      pthread_t t2{};
      check (pthread_create (&t1, nullptr, drain_tq_worker, &d1) == 0,
             "pthread_create drain_tq cpu 1");
      check (pthread_create (&t2, nullptr, drain_tq_worker, &d2) == 0,
             "pthread_create drain_tq cpu 2");

      while (ready.load (ktl::memory_order_acquire) < 2)
        {
          arch_pause ();
        }
      go.store (true, ktl::memory_order_release);

      // Concurrently cancel half of the migrating timers from CPU 0 while CPU 1
      // and CPU 2 are actively migrating them!
      size_t canceled_count = 0;
      for (size_t i = 0; i < per_cpu; i += 2)
        {
          if (mono1[i].cancel ())
            {
              canceled_count++;
            }
          if (mono2[i].cancel ())
            {
              canceled_count++;
            }
        }

      pthread_join (t1, nullptr);
      pthread_join (t2, nullptr);

      check (canceled_count == per_cpu,
             "all targeted migrating timers canceled");
      check (host_timer_hw_shutdown_count (1) >= 1
                 && host_timer_hw_shutdown_count (2) >= 1,
             "offline CPUs shut down local hardware timers");

      {
        irq_spin_lock_guard g1 (&g_bundles[1].tq.lock);
        check (g_bundles[1].tq.mono_tree.is_empty ()
                   && g_bundles[1].tq.boot_tree.is_empty (),
               "cpu 1 timer_queue completely drained");
      }
      {
        irq_spin_lock_guard g2 (&g_bundles[2].tq.lock);
        check (g_bundles[2].tq.mono_tree.is_empty ()
                   && g_bundles[2].tq.boot_tree.is_empty (),
               "cpu 2 timer_queue completely drained");
      }
      {
        irq_spin_lock_guard g0 (&g_bundles[0].tq.lock);
        check (g_bundles[0].tq.mono_tree.size () == per_cpu
                   && g_bundles[0].tq.boot_tree.size () == 2,
               "cpu 0 holds all remaining migrated timers");
      }

      // Cancel remaining timers cleanly before destruction.
      for (size_t i = 1; i < per_cpu; i += 2)
        {
          check (mono1[i].cancel () && mono2[i].cancel (),
                 "remaining migrated mono timers canceled on cpu 0");
        }
      check (boot1.cancel () && boot2.cancel (),
             "migrated boot timers canceled on cpu 0");

      timer_set_accepting (&g_bundles[1].tq, true);
      timer_set_accepting (&g_bundles[2].tq, true);
    }
}

// ---- Suite 7: Real CLOCK_MONOTONIC hardware clock sanity check ----

void
test_real_monotonic_clock_mode ()
{
  {
    const arch_irq_state_t st = arch_irq_save ();
    host_timer_use_real_clock ();
    time_init_early (NSEC_PER_SEC, arch_raw_ticks ());
    arch_irq_restore (st);
  }

  const time_ns_t t0 = mono_now_ns ();
  timer real_t;
  ktl::atomic<bool> fired{ false };
  real_t.set_oneshot (
      t0 + 2 * NSEC_PER_MSEC,
      [] (timer *, time_ns_t, void *arg) noexcept
        {
          static_cast<ktl::atomic<bool> *> (arg)->store (
              true, ktl::memory_order_release);
        },
      &fired);

  struct timespec req{ 0, 3'000'000 }; // 3 ms
  nanosleep (&req, nullptr);

  const time_ns_t t1 = mono_now_ns ();
  check (t1 >= t0 + 2 * NSEC_PER_MSEC, "real CLOCK_MONOTONIC advanced >= 2ms");
  host_timer_fire_irq_on_current_cpu ();
  check (fired.load (ktl::memory_order_acquire), "real-clock timer fired");
}

} // namespace

int
main ()
{
  setup_cpus ();
  test_time_timelines_and_calibration ();
  test_wavl_ordering_and_slack_coalescing ();
  test_preempt_timer_bypass ();
  test_concurrent_cancel_and_try_lock_or_cancel ();
  test_thread_mode_ktimer_and_cancel_sync ();
  test_concurrent_offline_drain_and_cross_cpu_cancel ();
  test_real_monotonic_clock_mode ();
  printf ("test_timer (MAX_CPUS=%zu, CACHE_LINE_SIZE=%zu): ALL PASSED\n",
          MAX_CPUS, CACHE_LINE_SIZE);
  return 0;
}
