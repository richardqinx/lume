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
// Per-CPU WAVL high-resolution one-shot timers, slack coalescing, cross-CPU
// safe cancellation, and ascending dual-lock CPU offline migration.

#include <lume/timer.h>

#include <ktl/algorithm.h>
#include <lume/assert.h>
#include <lume/compiler.h>
#include <lume/context.h>

namespace
{

// RAII guard acquiring two distinct timer_queues in ascending cpu_id order to
// prevent ABBA deadlock during concurrent CPU offline timer drains.
class TA_SCOPED_CAP dual_tq_guard
{
public:
  [[nodiscard]] dual_tq_guard (timer_queue *a, timer_queue *b) noexcept
      TA_ACQ (a->lock) TA_ACQ (b->lock) TA_NO_THREAD_SAFETY_ANALYSIS
      : m_first ((a->cpu_id < b->cpu_id) ? a : b),
        m_second ((a->cpu_id < b->cpu_id) ? b : a),
        m_saved_irq (m_first->lock.acquire ())
  {
    LX_DEBUG_ASSERT (a != b);
    m_second->lock.acquire_irqs_disabled ();
  }

  ~dual_tq_guard () noexcept TA_REL () TA_NO_THREAD_SAFETY_ANALYSIS
  {
    m_second->lock.release_keep_irqs_disabled ();
    m_first->lock.release (m_saved_irq);
  }

  dual_tq_guard (const dual_tq_guard &) = delete;
  dual_tq_guard &operator= (const dual_tq_guard &) = delete;

private:
  timer_queue *m_first;
  timer_queue *m_second;
  arch_irq_state_t m_saved_irq;
};

[[nodiscard]] timer_wavl_tree &
tree_for_clock (timer_queue *tq, clock_id clk) noexcept TA_REQ (tq->lock)
{
  LX_DEBUG_ASSERT (clk == clock_id::MONOTONIC || clk == clock_id::BOOT);
  return (clk == clock_id::MONOTONIC) ? tq->mono_tree : tq->boot_tree;
}

// Reprograms the local CPU's hardware one-shot timer to the minimum of:
//   1. mono_tree.front ()
//   2. boot_tree.front ()
//   3. preempt_deadline_ns
// Caller MUST be running on `tq->cpu_id` with local IRQs disabled and
// `tq->lock` held.
void
reprogram_local_hw_locked (timer_queue *tq, bool force_stop = false) noexcept
    TA_REQ (tq->lock)
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_DEBUG_ASSERT (cur_cpu ()->timer_q == tq);

  int64_t hw_ticks = TIME_INFINITE;

  time_ns_t mono_ns = tq->preempt_deadline_ns;
  if (!tq->mono_tree.is_empty ())
    {
      mono_ns = ktl::min (mono_ns, tq->mono_tree.front ().scheduled_ns ());
    }
  if (mono_ns != TIME_INFINITE)
    {
      if (const auto raw = mono_ns_to_raw_ticks (mono_ns))
        {
          hw_ticks = *raw;
        }
    }

  if (!tq->boot_tree.is_empty ())
    {
      const int64_t boot_raw
          = boot_ns_to_raw_ticks (tq->boot_tree.front ().scheduled_ns ());
      hw_ticks = ktl::min (hw_ticks, boot_raw);
    }

  if (hw_ticks == TIME_INFINITE)
    {
      if (force_stop || tq->next_hw_deadline_ticks != TIME_INFINITE)
        {
          arch_timer_stop ();
          tq->next_hw_deadline_ticks = TIME_INFINITE;
        }
      return;
    }

  if (hw_ticks != tq->next_hw_deadline_ticks)
    {
      arch_timer_set_oneshot (hw_ticks);
      tq->next_hw_deadline_ticks = hw_ticks;
    }
}

// Fast-path hardware bump when a new local deadline may be earlier than
// next_hw_deadline_ticks (avoids inspecting the other timeline's tree).
void
maybe_advance_local_hw (timer_queue *tq, clock_id clk,
                        time_ns_t new_ns) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_DEBUG_ASSERT (cur_cpu ()->timer_q == tq);
  if (new_ns == TIME_INFINITE)
    {
      return;
    }

  int64_t raw = TIME_INFINITE;
  if (clk == clock_id::MONOTONIC)
    {
      const auto maybe_raw = mono_ns_to_raw_ticks (new_ns);
      if (!maybe_raw)
        {
          return;
        }
      raw = *maybe_raw;
    }
  else
    {
      raw = boot_ns_to_raw_ticks (new_ns);
    }

  if (raw < tq->next_hw_deadline_ticks)
    {
      arch_timer_set_oneshot (raw);
      tq->next_hw_deadline_ticks = raw;
    }
}

// Computes O(log N) slack-coalesced scheduled timestamp in `tree` over
// [dl.earliest (), dl.latest ()] before inserting `t`.
void
compute_coalesced_deadline_locked (timer_queue *tq, timer_wavl_tree &tree,
                                   const deadline &dl,
                                   time_ns_t &out_scheduled,
                                   duration_ns_t &out_slack) noexcept
    TA_REQ (tq->lock)
{
  const time_ns_t ideal = dl.when;
  const time_ns_t earliest = dl.earliest ();
  const time_ns_t latest = dl.latest ();

  time_ns_t chosen = ideal;
  duration_ns_t applied = 0;

  if (!tree.is_empty () && dl.mode != slack_mode::NONE && dl.slack > 0
      && earliest < latest)
    {
      auto it_ge = tree.lower_bound ({ ideal, nullptr });
      const bool has_right
          = (it_ge != tree.end () && it_ge->scheduled_ns () <= latest);

      bool has_left = false;
      time_ns_t left_time = 0;
      if (it_ge != tree.begin ())
        {
          auto it_lt = it_ge;
          --it_lt;
          if (it_lt->scheduled_ns () >= earliest)
            {
              has_left = true;
              left_time = it_lt->scheduled_ns ();
            }
        }

      if (has_right && has_left)
        {
          const duration_ns_t delta_r = it_ge->scheduled_ns () - ideal;
          const duration_ns_t delta_l = ideal - left_time;
          // Prefer coalescing late on ties to avoid waking early.
          chosen = (delta_r <= delta_l) ? it_ge->scheduled_ns () : left_time;
          applied = chosen - ideal;
          tq->stats.coalesced++;
        }
      else if (has_right)
        {
          chosen = it_ge->scheduled_ns ();
          applied = chosen - ideal;
          tq->stats.coalesced++;
        }
      else if (has_left)
        {
          chosen = left_time;
          applied = chosen - ideal;
          tq->stats.coalesced++;
        }
    }

  out_scheduled = chosen;
  out_slack = applied;
}

// Processes all expired timers in `tree` up to `now`.  HARD_IRQ timers are
// invoked after releasing tq->lock (preventing 5a -> 5a nesting); THREAD
// timers are moved into tq->expired_thread_list and `out_wake_thread` is set.
} // namespace

void
timer_queue::tick_tree_locked (timer_wavl_tree &tree, time_ns_t now,
                               cpu_id_t self_id,
                               bool &out_wake_thread) noexcept
{
  while (!tree.is_empty ())
    {
      timer &front = tree.front ();
      if (now < front.scheduled_ns ()) [[likely]]
        {
          break;
        }

      timer *t = tree.pop_front ();
      LX_DEBUG_ASSERT (t != nullptr);

      if (t->mode () == timer_mode::THREAD)
        {
          t->m_fired_ns = now;
          expired_thread_list.push_back (t);
          out_wake_thread = true;
          continue;
        }

      // HARD_IRQ mode: publish m_active_cpu BEFORE clearing m_owner_cpu so
      // concurrent cancel () observing m_owner_cpu == INVALID is guaranteed to
      // observe m_active_cpu == self_id and wait until callback completion.
      const timer::callback_t cb = t->m_callback;
      void *const arg = t->m_arg;
      t->m_active_cpu.store (self_id, ktl::memory_order_release);
      t->m_owner_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
      stats.fired_hard_irq++;

      // Release tq->lock while keeping local IRQs disabled so the callback can
      // safely acquire wait_queue::m_lock (Level 5a) or re-arm this timer.
      lock.release_keep_irqs_disabled ();
      cb (t, now, arg);
      LX_DEBUG_ASSERT (arch_irqs_disabled ());
      lock.acquire_irqs_disabled ();

      t->m_active_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
    }
}

namespace
{

[[nodiscard]] cpu_id_t
select_accepting_online_cpu (cpu_id_t preferred,
                             const cpu_set &excluded) noexcept
{
  cpu_set online = cpu_online_snapshot (ktl::memory_order_acquire);
  excluded.for_each ([&online] (cpu_id_t id) noexcept { online.clear (id); });
  if (preferred != CPU_ID_INVALID && online.test (preferred))
    {
      return preferred;
    }
  auto first = online.find_first ();
  return first ? *first : CPU_ID_INVALID;
}

} // namespace

// ---- Reserved weak contract hooks ----

LX_WEAK void
sched_timer_tick_hard_irq (time_ns_t) noexcept
{
}

LX_WEAK void
timer_wake_ktimer_thread (cpu_id_t) noexcept
{
}

LX_WEAK void
timer_wait_thread_cancel (timer_queue *, const timer *t) noexcept
{
  while (t->is_active ())
    {
      arch_pause ();
    }
}

LX_WEAK void
timer_notify_thread_cancel_done (timer_queue *) noexcept
{
}

// ---- timer methods ----

timer::~timer () noexcept
{
  LX_DEBUG_ASSERT (!m_tree_node.in_container ());
  LX_DEBUG_ASSERT (!m_thread_node.in_container ());
  LX_DEBUG_ASSERT (m_owner_cpu.load (ktl::memory_order_acquire)
                   == CPU_ID_INVALID);
  LX_DEBUG_ASSERT (m_active_cpu.load (ktl::memory_order_acquire)
                   == CPU_ID_INVALID);
  LX_DEBUG_ASSERT (m_active_task.load (ktl::memory_order_acquire) == nullptr);
}

void
timer::set (const deadline &dl, callback_t cb, void *arg) noexcept
{
  LX_ASSERT (cb != nullptr);
  LX_ASSERT (m_clock_id == clock_id::MONOTONIC
             || m_clock_id == clock_id::BOOT);
  LX_DEBUG_ASSERT (dl.slack >= 0);

  if (dl.when == TIME_INFINITE)
    {
      return;
    }

  cpu_set excluded{};
  cpu_id_t notify_remote_cpu = CPU_ID_INVALID;

  while (true)
    {
      const arch_irq_state_t irq_state = arch_irq_save ();
      const cpu_id_t self_id = cur_cpu ()->cpu_id;
      const cpu_id_t target_id
          = select_accepting_online_cpu (self_id, excluded);
      LX_ASSERT (target_id != CPU_ID_INVALID);

      timer_queue *tq = cpu_by_id (target_id)->timer_q;
      tq->lock.acquire_irqs_disabled ();

      if (!tq->accepting_timers)
        {
          tq->lock.release (irq_state);
          excluded.set (target_id);
          continue;
        }

      LX_ASSERT (!m_tree_node.in_container ());
      LX_ASSERT (!m_thread_node.in_container ());

      const cpu_id_t active = m_active_cpu.load (ktl::memory_order_acquire);
      const bool self_rearm
          = (m_mode == timer_mode::HARD_IRQ)
                ? (active == self_id && in_hard_irq ())
                : (m_active_task.load (ktl::memory_order_acquire) == current ()
                   && current () != nullptr);
      if (self_rearm) [[unlikely]]
        {
          // Dekker seq_cst handshake with concurrent cancel (): publish
          // m_owner_cpu first, then re-read m_canceling so neither side can
          // miss the other and leave behind a zombie re-armed timer.
          m_owner_cpu.store (target_id, ktl::memory_order_seq_cst);
          if (m_canceling.load (ktl::memory_order_seq_cst))
            {
              m_owner_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
              tq->lock.release (irq_state);
              return;
            }
        }
      else
        {
          LX_ASSERT (active == CPU_ID_INVALID);
          m_canceling.store (false, ktl::memory_order_release);
        }

      m_callback = cb;
      m_arg = arg;

      timer_wavl_tree &tree = tree_for_clock (tq, m_clock_id);
      time_ns_t scheduled = dl.when;
      duration_ns_t slack_applied = 0;
      compute_coalesced_deadline_locked (tq, tree, dl, scheduled,
                                         slack_applied);
      m_scheduled_ns = scheduled;
      m_slack_applied = slack_applied;

      const timer *old_head = tree.is_empty () ? nullptr : &tree.front ();
      tree.insert (this);
      const bool became_head = (&tree.front () == this) && (old_head != this);

      if (!self_rearm)
        {
          m_owner_cpu.store (target_id, ktl::memory_order_release);
        }
      tq->stats.created++;

      if (became_head)
        {
          if (target_id == self_id)
            {
              maybe_advance_local_hw (tq, m_clock_id, m_scheduled_ns);
            }
          else
            {
              notify_remote_cpu = target_id;
            }
        }

      tq->lock.release (irq_state);
      break;
    }

  if (notify_remote_cpu != CPU_ID_INVALID)
    {
      arch_send_ipi (cpu_set::single (notify_remote_cpu),
                     ipi_reason::RESCHEDULE);
    }
}

bool
timer::cancel_impl (bool allow_block) noexcept
{
  // Dekker seq_cst handshake with self-rearming timer::set () and immediate
  // cancellation signal for try_lock_or_cancel ().
  m_canceling.store (true, ktl::memory_order_seq_cst);

  bool removed_before_fire = false;

  while (true)
    {
      const cpu_id_t owner = m_owner_cpu.load (ktl::memory_order_seq_cst);
      if (owner == CPU_ID_INVALID)
        {
          break;
        }

      timer_queue *tq = cpu_by_id (owner)->timer_q;
      const arch_irq_state_t irq_state = tq->lock.acquire ();

      // Re-verify owner under tq->lock (NetBSD callout_lock retry pattern in
      // case the timer migrated to another CPU during offline drain).
      if (m_owner_cpu.load (ktl::memory_order_relaxed) != owner)
        {
          tq->lock.release (irq_state);
          continue;
        }

      // Check self-cancellation from inside our own callback.
      const cpu_id_t self_id = cur_cpu ()->cpu_id;
      const bool self_cancel
          = (m_mode == timer_mode::HARD_IRQ)
                ? (m_active_cpu.load (ktl::memory_order_relaxed) == self_id
                   && in_hard_irq ())
                : (m_active_task.load (ktl::memory_order_acquire) == current ()
                   && current () != nullptr);
      if (self_cancel) [[unlikely]]
        {
          tq->lock.release (irq_state);
          return false;
        }

      if (m_tree_node.in_container ())
        {
          timer_wavl_tree &tree = tree_for_clock (tq, m_clock_id);
          const bool was_head = (&tree.front () == this);
          (void)tree.erase (*this);
          m_owner_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
          tq->stats.canceled++;
          removed_before_fire = true;

          // Locally reprogram hardware timer if we removed the head; remote
          // head removal uses lazy hardware correction to avoid IPI storms.
          if (was_head && owner == self_id)
            {
              reprogram_local_hw_locked (tq);
            }
        }
      else if (m_thread_node.in_container ())
        {
          (void)tq->expired_thread_list.erase (*this);
          m_owner_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
          tq->stats.canceled++;
          removed_before_fire = true;
        }

      tq->lock.release (irq_state);
      break;
    }

  if (removed_before_fire)
    {
      return true;
    }

  // Self-cancel guard when callback already cleared m_owner_cpu.
  {
    const arch_irq_state_t irq_state = arch_irq_save ();
    const cpu_id_t self_id = cur_cpu ()->cpu_id;
    const bool is_self
        = (m_mode == timer_mode::HARD_IRQ)
              ? (m_active_cpu.load (ktl::memory_order_acquire) == self_id
                 && in_hard_irq ())
              : (m_active_task.load (ktl::memory_order_acquire) == current ()
                 && current () != nullptr);
    arch_irq_restore (irq_state);
    if (is_self) [[unlikely]]
      {
        return false;
      }
  }

  // Wait until any in-flight callback completes:
  // - timer_mode::THREAD + cancel (): non-blocking (never spin on a sleeping /
  //   preemptible callback); caller must call cancel_sync () before destroy.
  // - timer_mode::THREAD + cancel_sync (): block via timer_wait_thread_cancel
  //   on the exact timer_queue currently executing this callback.
  // - timer_mode::HARD_IRQ: spin-wait (non-preemptible, bounded IRQ callback).
  if (m_mode == timer_mode::THREAD)
    {
      if (!allow_block)
        {
          return false;
        }
      LX_DEBUG_ASSERT (can_sleep ());
      while (true)
        {
          const cpu_id_t active
              = m_active_cpu.load (ktl::memory_order_acquire);
          if (active == CPU_ID_INVALID)
            {
              break;
            }
          timer_wait_thread_cancel (cpu_by_id (active)->timer_q, this);
        }
    }
  else
    {
      while (m_active_cpu.load (ktl::memory_order_acquire) != CPU_ID_INVALID)
        {
          arch_pause ();
        }
    }

  return false;
}

bool
timer::cancel () noexcept
{
  return cancel_impl (/*allow_block=*/false);
}

bool
timer::cancel_sync () noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());
  return cancel_impl (/*allow_block=*/true);
}

bool
timer::try_lock_or_cancel (irq_spin_lock &lock,
                           arch_irq_state_t &out_state) noexcept
{
  while (!lock.try_acquire (out_state))
    {
      if (m_canceling.load (ktl::memory_order_acquire))
        {
          return false;
        }
      arch_pause ();
    }
  return true;
}

bool
timer::try_lock_or_cancel (spin_lock &lock) noexcept
{
  while (!lock.try_acquire ())
    {
      if (m_canceling.load (ktl::memory_order_acquire))
        {
          return false;
        }
      arch_pause ();
    }
  return true;
}

// ---- timer_queue operations ----

void
timer_init_queue (timer_queue *tq, cpu_id_t cpu_id) noexcept
{
  LX_ASSERT (tq != nullptr && cpu_id < MAX_CPUS);
  tq->cpu_id = cpu_id;
  tq->preempt_deadline_ns = TIME_INFINITE;
  tq->next_hw_deadline_ticks = TIME_INFINITE;
  {
    irq_spin_lock_guard guard (&tq->lock);
    tq->accepting_timers = false;
    tq->stats = {};
  }
}

void
timer_set_accepting (timer_queue *tq, bool accepting) noexcept
{
  LX_ASSERT (tq != nullptr);
  irq_spin_lock_guard guard (&tq->lock);
  tq->accepting_timers = accepting;
}

void
timer_preempt_reset (time_ns_t deadline_ns) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  timer_queue *tq = cur_cpu ()->timer_q;
  tq->preempt_deadline_ns = deadline_ns;
  maybe_advance_local_hw (tq, clock_id::MONOTONIC, deadline_ns);
}

bool
timer_preempt_armed () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  return cur_cpu ()->timer_q->preempt_deadline_ns != TIME_INFINITE;
}

void
timer_reprogram_local_hw () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  timer_queue *tq = cur_cpu ()->timer_q;
  tq->lock.acquire_irqs_disabled ();
  reprogram_local_hw_locked (tq);
  tq->lock.release_keep_irqs_disabled ();
}

void
timer_tick_hard_irq () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());

  cpu_local *cur = cur_cpu ();
  timer_queue *tq = cur->timer_q;
  const cpu_id_t self_id = cur->cpu_id;

  // Platform one-shot fired; invalidate cached hardware deadline so any
  // callback re-arming at the same tick still reprograms hardware, while
  // remembering whether hardware was armed so drain invokes arch_timer_stop ().
  const bool hw_was_armed = (tq->next_hw_deadline_ticks != TIME_INFINITE);
  tq->next_hw_deadline_ticks = TIME_INFINITE;

  const mono_and_boot_time now = mono_and_boot_now_ns ();

  // Service dedicated preemption timer BEFORE acquiring timer_queue::lock.
  if (now.mono_ns >= tq->preempt_deadline_ns)
    {
      tq->preempt_deadline_ns = TIME_INFINITE;
      sched_timer_tick_hard_irq (now.mono_ns);
    }

  bool wake_thread = false;
  tq->lock.acquire_irqs_disabled ();
  tq->tick_tree_locked (tq->mono_tree, now.mono_ns, self_id, wake_thread);
  tq->tick_tree_locked (tq->boot_tree, now.boot_ns, self_id, wake_thread);
  reprogram_local_hw_locked (tq, hw_was_armed);
  tq->lock.release_keep_irqs_disabled ();

  if (wake_thread)
    {
      timer_wake_ktimer_thread (self_id);
    }
}

uint32_t
timer_thread_drain_expired (timer_queue *tq) noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());
  LX_ASSERT (tq != nullptr);

  uint32_t executed = 0;
  while (true)
    {
      timer *t = nullptr;
      timer::callback_t cb = nullptr;
      void *arg = nullptr;
      time_ns_t fired_ns = 0;

      {
        irq_spin_lock_guard guard (&tq->lock);
        if (tq->expired_thread_list.is_empty ())
          {
            break;
          }
        t = tq->expired_thread_list.pop_front ();
        cb = t->m_callback;
        arg = t->m_arg;
        fired_ns = t->m_fired_ns;

        // Publish m_active_task and m_active_cpu (tq->cpu_id, which owns the
        // cancel_done notification) BEFORE clearing m_owner_cpu.
        t->m_active_task.store (current (), ktl::memory_order_release);
        t->m_active_cpu.store (tq->cpu_id, ktl::memory_order_release);
        t->m_owner_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
        tq->stats.fired_thread++;
      }

      // Execute callback in full THREAD context (sleeping locks allowed).
      cb (t, fired_ns, arg);
      executed++;

      {
        irq_spin_lock_guard guard (&tq->lock);
        t->m_active_task.store (nullptr, ktl::memory_order_release);
        t->m_active_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
      }
      timer_notify_thread_cancel_done (tq);
    }

  return executed;
}

void
timer_drain_offline_cpu (timer_queue *src_tq) noexcept
{
  LX_ASSERT (src_tq != nullptr);

  preempt_guard drain_guard;
  const cpu_id_t src_id = src_tq->cpu_id;

  // Stop accepting new timers on src_tq and clear local preemption timer.
  {
    irq_spin_lock_guard guard (&src_tq->lock);
    src_tq->accepting_timers = false;
    if (cur_cpu ()->cpu_id == src_id)
      {
        src_tq->preempt_deadline_ns = TIME_INFINITE;
        src_tq->next_hw_deadline_ticks = TIME_INFINITE;
        arch_timer_shutdown ();
      }
  }

  cpu_set excluded = cpu_set::single (src_id);
  cpu_id_t dst_id = CPU_ID_INVALID;
  bool dst_head_advanced = false;
  bool dst_wake_thread = false;

  while (true)
    {
      bool any_left = false;
      {
        irq_spin_lock_guard guard (&src_tq->lock);
        any_left = !src_tq->mono_tree.is_empty ()
                   || !src_tq->boot_tree.is_empty ()
                   || !src_tq->expired_thread_list.is_empty ();
      }
      if (!any_left)
        {
          break;
        }

      dst_id = select_accepting_online_cpu (CPU_ID_INVALID, excluded);
      LX_ASSERT (dst_id != CPU_ID_INVALID);
      timer_queue *dst_tq = cpu_by_id (dst_id)->timer_q;

      bool dst_accepting = false;
      {
        dual_tq_guard guard (src_tq, dst_tq);
        dst_accepting = dst_tq->accepting_timers;
        if (dst_accepting)
          {
            const time_ns_t old_mono_head
                = dst_tq->mono_tree.is_empty ()
                      ? TIME_INFINITE
                      : dst_tq->mono_tree.front ().scheduled_ns ();
            while (!src_tq->mono_tree.is_empty ())
              {
                timer *t = src_tq->mono_tree.pop_front ();
                dst_tq->mono_tree.insert (t);
                t->m_owner_cpu.store (dst_id, ktl::memory_order_release);
              }
            if (!dst_tq->mono_tree.is_empty ()
                && dst_tq->mono_tree.front ().scheduled_ns () < old_mono_head)
              {
                dst_head_advanced = true;
              }

            const time_ns_t old_boot_head
                = dst_tq->boot_tree.is_empty ()
                      ? TIME_INFINITE
                      : dst_tq->boot_tree.front ().scheduled_ns ();
            while (!src_tq->boot_tree.is_empty ())
              {
                timer *t = src_tq->boot_tree.pop_front ();
                dst_tq->boot_tree.insert (t);
                t->m_owner_cpu.store (dst_id, ktl::memory_order_release);
              }
            if (!dst_tq->boot_tree.is_empty ()
                && dst_tq->boot_tree.front ().scheduled_ns () < old_boot_head)
              {
                dst_head_advanced = true;
              }

            while (!src_tq->expired_thread_list.is_empty ())
              {
                timer *t = src_tq->expired_thread_list.pop_front ();
                dst_tq->expired_thread_list.push_back (t);
                t->m_owner_cpu.store (dst_id, ktl::memory_order_release);
                dst_wake_thread = true;
              }

            if (dst_head_advanced && cur_cpu ()->cpu_id == dst_id)
              {
                reprogram_local_hw_locked (dst_tq);
                dst_head_advanced = false;
              }
          }
      }

      if (!dst_accepting)
        {
          excluded.set (dst_id);
        }
    }

  if (dst_head_advanced && dst_id != CPU_ID_INVALID)
    {
      arch_send_ipi (cpu_set::single (dst_id), ipi_reason::RESCHEDULE);
    }
  if (dst_wake_thread && dst_id != CPU_ID_INVALID)
    {
      timer_wake_ktimer_thread (dst_id);
    }
}
