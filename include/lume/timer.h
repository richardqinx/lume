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
// Per-CPU WAVL high-resolution one-shot timers and scheduler preemption timer.

#ifndef LUME_TIMER_H
#define LUME_TIMER_H

#include <stdint.h>

#include <kbl/intrusive_double_list.h>
#include <kbl/intrusive_wavl_tree.h>
#include <ktl/atomic.h>
#include <lume/arch_cpu.h>
#include <lume/cpu_local.h>
#include <lume/spin_lock.h>
#include <lume/time.h>
#include <lume/thread_annotations.h>

struct timer_queue;
class timer;

// Execution context in which a timer's callback is invoked.
enum class timer_mode : uint8_t
{
  // Executed directly in HARD_IRQ context after releasing timer_queue::lock.
  // Reserved for short non-sleeping kernel operations (e.g. wait_queue timeout
  // wakeup).  Must not sleep or acquire sleeping locks.
  HARD_IRQ = 0,

  // Dispatched to the per-CPU ktimer/<cpu> thread in THREAD context (Lume has
  // no softirq).  Safe to acquire mutex/rwlock and perform driver work.
  THREAD = 1,
};

// Total-order WAVL key preventing collisions among identical deadlines.
struct timer_key
{
  time_ns_t scheduled_ns = 0;
  const timer *ptr = nullptr;
};

// Zero-allocation intrusive high-resolution one-shot timer.
class timer
{
public:
  using callback_t = void (*) (timer *t, time_ns_t now_ns, void *arg) noexcept;

  constexpr explicit timer (clock_id clk = clock_id::MONOTONIC,
                            timer_mode mode = timer_mode::HARD_IRQ) noexcept
      : m_clock_id (clk), m_mode (mode)
  {
  }

  // Debug-asserts the timer is neither queued nor actively firing on any CPU.
  ~timer () noexcept;

  timer (const timer &) = delete;
  timer &operator= (const timer &) = delete;
  timer (timer &&) = delete;
  timer &operator= (timer &&) = delete;

  // Arms this timer to fire once according to `dl` (supporting slack
  // coalescing).  Safe from THREAD, PREEMPT_DISABLED, or HARD_IRQ context
  // (including re-arming from within its own callback).
  void set (const deadline &dl, callback_t cb, void *arg) noexcept;

  void
  set_oneshot (time_ns_t when_ns, callback_t cb, void *arg) noexcept
  {
    set (deadline::no_slack (when_ns), cb, arg);
  }

  // Cancels a pending timer (from WAVL tree or expired_thread_list).
  // Returns true iff the timer was canceled before firing (callback will not
  // run).  Returns false if already fired, currently running, or not armed.
  //
  // Synchronization guarantee when returning false (not self-canceling):
  // - timer_mode::HARD_IRQ: spins until any in-flight callback on another CPU
  //   completes so caller may safely destroy the timer immediately.
  // - timer_mode::THREAD: non-blocking (sets m_canceling so try_lock_or_cancel
  //   aborts immediately, but does NOT spin-wait on a preemptible/sleeping
  //   callback).  Callers MUST invoke cancel_sync () in THREAD context before
  //   destroying a timer_mode::THREAD timer or its context.
  [[nodiscard]] bool cancel () noexcept;

  // Synchronous cancel (callable in THREAD context): removes pending timer or,
  // if a timer_mode::THREAD callback is currently running on a ktimer/<cpu>
  // thread, blocks via timer_wait_thread_cancel () until it completes.
  [[nodiscard]] bool cancel_sync () noexcept;

  // Deadlock-breaking helpers for callbacks that must acquire a lock which a
  // concurrent cancel () caller may already hold.  Returns true iff `lock` was
  // acquired; returns false immediately if cancel () has been requested.
  [[nodiscard]] bool try_lock_or_cancel (irq_spin_lock &lock,
                                         arch_irq_state_t &out_state) noexcept
      TA_TRY_ACQ (true, lock);
  [[nodiscard]] bool try_lock_or_cancel (spin_lock &lock) noexcept
      TA_TRY_ACQ (true, lock);

  [[nodiscard]] clock_id
  clock () const noexcept
  {
    return m_clock_id;
  }

  [[nodiscard]] timer_mode
  mode () const noexcept
  {
    return m_mode;
  }

  [[nodiscard]] time_ns_t
  scheduled_ns () const noexcept
  {
    return m_scheduled_ns;
  }

  [[nodiscard]] duration_ns_t
  slack_applied_ns () const noexcept
  {
    return m_slack_applied;
  }

  [[nodiscard]] bool
  is_canceling () const noexcept
  {
    return m_canceling.load (ktl::memory_order_acquire);
  }

  [[nodiscard]] bool
  is_active () const noexcept
  {
    return m_active_cpu.load (ktl::memory_order_acquire) != CPU_ID_INVALID;
  }

private:
  friend struct timer_key_traits;
  friend struct timer_wavl_node_traits;
  friend struct timer_thread_node_traits;
  friend struct timer_queue;
  friend void timer_tick_hard_irq () noexcept;
  friend uint32_t timer_thread_drain_expired (timer_queue *tq) noexcept;
  friend void timer_drain_offline_cpu (timer_queue *src_tq) noexcept;

  [[nodiscard]] bool cancel_impl (bool allow_block) noexcept;

  time_ns_t m_scheduled_ns = 0;
  duration_ns_t m_slack_applied = 0;
  time_ns_t m_fired_ns = 0;
  callback_t m_callback = nullptr;
  void *m_arg = nullptr;

  // Task currently executing a timer_mode::THREAD callback (or nullptr).
  // Distinguishes true self-cancellation from another thread on the same CPU
  // calling cancel_sync () while ktimer/<cpu> is preempted/blocked mid-callback.
  ktl::atomic<task_struct *> m_active_task{ nullptr };

  kbl::doubly_linked_list_node_state<timer *> m_thread_node{};
  kbl::wavl_tree_node_state<timer *> m_tree_node{};

  // CPU owning the timer_queue currently holding this timer (or
  // CPU_ID_INVALID).  Modified only under that timer_queue::lock.
  ktl::atomic<cpu_id_t> m_owner_cpu{ CPU_ID_INVALID };

  // CPU currently executing this timer's callback (or CPU_ID_INVALID).
  ktl::atomic<cpu_id_t> m_active_cpu{ CPU_ID_INVALID };

  const clock_id m_clock_id;
  const timer_mode m_mode;

  // Set true by cancel () / cancel_sync () so try_lock_or_cancel () aborts.
  ktl::atomic<bool> m_canceling{ false };
};

struct timer_key_traits
{
  static timer_key
  get_key (const timer &obj) noexcept
  {
    return { obj.m_scheduled_ns, &obj };
  }

  static bool
  less_than (const timer_key &a, const timer_key &b) noexcept
  {
    if (a.scheduled_ns != b.scheduled_ns)
      {
        return a.scheduled_ns < b.scheduled_ns;
      }
    return reinterpret_cast<uintptr_t> (a.ptr)
           < reinterpret_cast<uintptr_t> (b.ptr);
  }

  static bool
  equal_to (const timer_key &a, const timer_key &b) noexcept
  {
    return a.scheduled_ns == b.scheduled_ns && a.ptr == b.ptr;
  }
};

struct timer_wavl_node_traits
{
  static kbl::wavl_tree_node_state<timer *> &
  node_state (timer &obj) noexcept
  {
    return obj.m_tree_node;
  }
};

struct timer_thread_node_traits
{
  static kbl::doubly_linked_list_node_state<timer *> &
  node_state (timer &obj) noexcept
  {
    return obj.m_thread_node;
  }
};

using timer_wavl_tree
    = kbl::wavl_tree<timer_key, timer *, timer_key_traits,
                     kbl::default_object_tag, kbl::size_order::CONSTANT,
                     timer_wavl_node_traits>;

using timer_thread_list
    = kbl::doubly_linked_list<timer *, kbl::default_object_tag,
                              kbl::size_order::N, timer_thread_node_traits>;

struct timer_stats
{
  uint64_t created = 0;
  uint64_t coalesced = 0;
  uint64_t fired_hard_irq = 0;
  uint64_t fired_thread = 0;
  uint64_t canceled = 0;
};

// Per-CPU high-resolution timer queue with dedicated Level 5a lock and
// lockless local scheduler preemption deadline bypass.
struct alignas (CACHE_LINE_SIZE) timer_queue
{
  // Level 5a leaf lock: protects mono_tree, boot_tree, expired_thread_list,
  // accepting_timers, and stats.  Never held while invoking callbacks.
  irq_spin_lock lock;

  cpu_id_t cpu_id = CPU_ID_INVALID;
  bool accepting_timers TA_GUARDED (lock) = false;

  timer_wavl_tree mono_tree TA_GUARDED (lock);
  timer_wavl_tree boot_tree TA_GUARDED (lock);
  timer_thread_list expired_thread_list TA_GUARDED (lock);
  timer_stats stats TA_GUARDED (lock){};

  // Strictly CPU-private (accessed ONLY on cpu_id with local IRQs disabled):
  // - preempt_deadline_ns: scheduler preemption bypass (never enters trees or
  //   migrates on CPU offline).
  // - next_hw_deadline_ticks: cached raw ticks currently programmed in hardware.
  time_ns_t preempt_deadline_ns = TIME_INFINITE;
  int64_t next_hw_deadline_ticks = TIME_INFINITE;

  void tick_tree_locked (timer_wavl_tree &tree, time_ns_t now,
                         cpu_id_t self_id, bool &out_wake_thread) noexcept
      TA_REQ (lock);
};

// Initializes a per-CPU timer_queue before cpu_publish_registered ().
void timer_init_queue (timer_queue *tq, cpu_id_t cpu_id) noexcept;

// Opens/closes timer acceptance on a CPU's timer_queue.
void timer_set_accepting (timer_queue *tq, bool accepting) noexcept;

// ---- Scheduler preemption timer bypass (local CPU, IRQs disabled) ----

// Arms, resets, or cancels (when deadline_ns == TIME_INFINITE) the calling
// CPU's dedicated preemption timer.
void timer_preempt_reset (time_ns_t deadline_ns) noexcept;

[[nodiscard]] bool timer_preempt_armed () noexcept;

// ---- Hardware interrupt and ktimer/<cpu> thread entry points ----

// Invoked from the per-CPU hardware timer interrupt handler (IRQs disabled).
void timer_tick_hard_irq () noexcept;

// Invoked by the per-CPU ktimer/<cpu> thread in THREAD context to execute all
// expired timer_mode::THREAD callbacks queued on `tq`.  Returns count executed.
uint32_t timer_thread_drain_expired (timer_queue *tq) noexcept;

// Reprograms the calling CPU's hardware one-shot timer to min(mono_tree,
// boot_tree, preempt_deadline_ns) (e.g. after suspend resume or cross-CPU
// update).  Caller must have local IRQs disabled.
void timer_reprogram_local_hw () noexcept;

// Marks src_tq non-accepting, migrates all pending mono_tree, boot_tree, and
// expired_thread_list timers to an online accepting CPU using ascending
// dual-lock order, and shuts down local timer hardware if running on src_tq's
// CPU.
void timer_drain_offline_cpu (timer_queue *src_tq) noexcept;

// ---- Reserved strong-override contract hooks for scheduler / wait_queue ----

// Called from timer_tick_hard_irq () before acquiring timer_queue::lock when
// the local preemption deadline expires.  Overridden by the scheduler.
void sched_timer_tick_hard_irq (time_ns_t now_mono_ns) noexcept;

// Called outside timer_queue::lock when one or more timer_mode::THREAD timers
// have been moved to cpu_id's expired_thread_list.  Overridden by ktimer/<cpu>.
void timer_wake_ktimer_thread (cpu_id_t cpu_id) noexcept;

// Blocking wait/notification hooks used by timer::cancel_sync () when a
// timer_mode::THREAD callback is actively running on `tq`.  Overridden once
// wait_queue is linked; default falls back to arch_pause () spin.
void timer_wait_thread_cancel (timer_queue *tq, const timer *t) noexcept;
void timer_notify_thread_cancel_done (timer_queue *tq) noexcept;

#endif // LUME_TIMER_H
