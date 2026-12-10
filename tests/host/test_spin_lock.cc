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
// Host concurrency, thread-safety, and grace-period tests for Layer 1
// execution context, task_struct, spin_lock, and irq_spin_lock.

#include "arch_host.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include <kbl/auto_lock.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lume/context.h>
#include <lume/cpu_local.h>
#include <lume/spin_lock.h>
#include <lume/task.h>

// Defined in kernel/cpu_local.cc; used by the host harness to simulate
// cpu_mark_online () / cpu_go_offline () transitions before Layer 2 scheduler.
extern atomic_cpu_set g_online_cpus;

struct runqueue
{
  uint32_t id = 0;
};
struct tlb_shootdown_slot
{
  uint32_t id = 0;
};
struct timer_queue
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

void
check (bool cond, const char *msg)
{
  if (!cond)
    {
      fprintf (stderr, "TEST FAILED: %s\n", msg);
      exit (1);
    }
}

ktl::atomic<uint32_t> g_sched_preempt_calls{ 0 };

} // namespace

// Strong override of LX_WEAK sched_preempt () to verify deferred preemption
// trigger when preempt_enable () drops preempt_count to 0.
void
sched_preempt () noexcept
{
  cpu_local *cpu = cpu_by_id (cur_cpu_id_unsafe ());
  (void)cpu->resched_flags.exchange (0, ktl::memory_order_acq_rel);
  g_sched_preempt_calls.fetch_add (1, ktl::memory_order_acq_rel);
}

namespace
{

constexpr size_t TEST_CPUS = MAX_CPUS < 4 ? MAX_CPUS : 4;

struct test_cpu_storage
{
  task_struct task{};
  runqueue rq{};
  tlb_shootdown_slot tlb{};
  timer_queue tq{};
  cpu_asid_state asid{};
  per_cpu_slab_cache slab{};
};

ktl::array<test_cpu_storage, TEST_CPUS> g_storage{};

// Struct exercising Clang -Wthread-safety annotations on both lock types.
struct guarded_state
{
  spin_lock lock;
  uint64_t spin_counter TA_GUARDED (lock) = 0;

  irq_spin_lock irq_lock;
  uint64_t irq_counter TA_GUARDED (irq_lock) = 0;

  void
  inc_spin_auto () noexcept
  {
    kbl::auto_lock<spin_lock> guard (&lock);
    spin_counter++;
  }

  bool
  try_inc_spin () noexcept
  {
    if (lock.try_acquire ())
      {
        spin_counter++;
        lock.release ();
        return true;
      }
    return false;
  }

  void
  inc_irq_guard () noexcept
  {
    irq_spin_lock_guard guard (&irq_lock);
    irq_counter++;
  }

  bool
  try_inc_irq () noexcept
  {
    arch_irq_state_t state = 0;
    if (irq_lock.try_acquire (state))
      {
        irq_counter++;
        irq_lock.release (state);
        return true;
      }
    return false;
  }

  void
  touch_spin_via_assert_held () noexcept
  {
    lock.assert_held ();
    spin_counter += 0;
  }

  void
  touch_irq_via_assert_held () noexcept
  {
    irq_lock.assert_held ();
    irq_counter += 0;
  }
};

void
test_early_boot_and_context ()
{
  // Before cpu_mark_online () sets current_task, local IRQs are masked and
  // current () == nullptr. Preemption helpers and irq_spin_lock must work.
  cpu_init_boot ();
  check (current () == nullptr, "early boot current () == nullptr");
  check (preempt_count () == 0, "early boot preempt_count == 0");
  check (!is_preemptible (), "early boot not preemptible");
  check (!can_sleep (), "early boot cannot sleep");

  preempt_disable ();
  preempt_enable_no_resched ();
  preempt_enable ();
  check (preempt_count () == 0, "early boot preempt helpers are no-ops");

  {
    irq_spin_lock early_lock;
    irq_spin_lock_guard guard (&early_lock);
    check (early_lock.is_held (), "early boot irq_spin_lock held");
    check (arch_irqs_disabled (), "early boot IRQs stay disabled");
  }

  // Publish BSP subsystems and bind CPU 0's task_struct.
  cpu_local *cpu0 = cpu_by_id (0);
  g_storage[0].task.tid = 1;
  g_storage[0].task.kind = task_kind::KERNEL;
  cpu_publish_registered (cpu0, { &g_storage[0].task, &g_storage[0].rq,
                                  &g_storage[0].tlb, &g_storage[0].tq,
                                  &g_storage[0].asid, &g_storage[0].slab });
  cpu0->current_task.store (&g_storage[0].task, ktl::memory_order_release);
  g_storage[0].task.curr_cpu.store (0, ktl::memory_order_release);
  cpu0->state.store (cpu_state::ONLINE, ktl::memory_order_release);
  g_online_cpus.set_bit (0, ktl::memory_order_release);

  // Register APs once for subsequent multi-CPU tests.
  for (size_t i = 1; i < TEST_CPUS; ++i)
    {
      g_storage[i].task.tid = static_cast<tid_t> (i + 1);
      g_storage[i].task.kind = task_kind::KERNEL;
      cpu_local *ap = cpu_register_ap (
          { &g_storage[i].task, &g_storage[i].rq, &g_storage[i].tlb,
            &g_storage[i].tq, &g_storage[i].asid, &g_storage[i].slab });
      check (ap == cpu_by_id (static_cast<cpu_id_t> (i)), "AP id matches");
    }

  host_enable_irqs ();

  check (current () == &g_storage[0].task, "current () == cpu0 task");
  check (preempt_count () == 0, "THREAD preempt_count == 0");
  check (is_preemptible (), "THREAD is_preemptible");
  check (can_sleep (), "THREAD can_sleep");

  // Nested preempt_disable / preempt_guard + cur_cpu () with IRQs enabled
  // (exercises strong cur_cpu_preempt_disabled_debug () override).
  preempt_disable ();
  check (preempt_count () == 1, "preempt_count == 1");
  check (!is_preemptible (), "PREEMPT_DISABLED not preemptible");
  check (!can_sleep (), "PREEMPT_DISABLED cannot sleep");
  check (!arch_irqs_disabled (), "IRQs remain enabled under preempt_disable");
  check (cur_cpu () == cpu0, "cur_cpu () succeeds with IRQs enabled");

  {
    preempt_guard guard;
    check (preempt_count () == 2, "nested preempt_guard increments to 2");
    guard.release ();
    check (preempt_count () == 1, "early preempt_guard::release decrements");
  }
  preempt_enable ();
  check (preempt_count () == 0 && can_sleep (), "restored to THREAD");

  // Deferred reschedule check on preempt_enable () vs
  // preempt_enable_no_resched ().
  g_sched_preempt_calls.store (0, ktl::memory_order_release);
  preempt_disable ();
  cpu0->resched_flags.fetch_or (static_cast<uint32_t> (resched_bits::PREEMPT),
                                ktl::memory_order_release);
  preempt_enable_no_resched ();
  check (g_sched_preempt_calls.load (ktl::memory_order_acquire) == 0,
         "preempt_enable_no_resched does not invoke sched_preempt");

  preempt_disable ();
  preempt_enable ();
  check (g_sched_preempt_calls.load (ktl::memory_order_acquire) == 1,
         "preempt_enable invokes sched_preempt when resched_flags != 0");
  check (cpu0->resched_flags.load (ktl::memory_order_acquire) == 0,
         "sched_preempt cleared resched_flags");

  // HARD_IRQ context + irq_spin_lock pairing.
  host_enter_hard_irq ();
  check (in_hard_irq (), "in_hard_irq true");
  check (!is_preemptible () && !can_sleep (), "HARD_IRQ cannot preempt/sleep");
  {
    irq_spin_lock irq_lock;
    irq_spin_lock_guard guard (&irq_lock);
    check (preempt_count () == 1, "irq_spin_lock increments preempt_count");
    check (irq_lock.is_held (), "irq_spin_lock held in HARD_IRQ");
  }
  check (preempt_count () == 0, "preempt_count restored inside HARD_IRQ");
  check (arch_irqs_disabled (), "IRQs remain masked inside HARD_IRQ");
  host_exit_hard_irq ();
  host_enable_irqs ();
  check (can_sleep (), "back in THREAD after HARD_IRQ");
}

void
test_task_struct_and_heuristic ()
{
  static_assert (alignof (task_struct) >= CACHE_LINE_SIZE
                 && alignof (task_struct) >= 16);

  preempt_guard guard;
  check (!task_is_running_on_cpu (nullptr), "nullptr is not running");
  check (task_is_running_on_cpu (&g_storage[0].task),
         "cpu0 task is running on cpu0");

  g_storage[0].task.curr_cpu.store (CPU_ID_INVALID, ktl::memory_order_release);
  check (!task_is_running_on_cpu (&g_storage[0].task),
         "task with CPU_ID_INVALID is not running");
  g_storage[0].task.curr_cpu.store (0, ktl::memory_order_release);
}

// Intentional same-thread contended probe to verify failed try_acquire ()
// unwinds preempt_count and IRQ state even when MAX_CPUS == 1.
[[nodiscard]] bool
probe_contended_spin_try_acquire (spin_lock *lock) TA_NO_THREAD_SAFETY_ANALYSIS
{
  return lock->try_acquire ();
}

[[nodiscard]] bool
probe_contended_irq_try_acquire (irq_spin_lock *lock, arch_irq_state_t &out)
    TA_NO_THREAD_SAFETY_ANALYSIS
{
  return lock->try_acquire (out);
}

void
test_lock_basics_and_handoff ()
{
  guarded_state st;

  st.inc_spin_auto ();
  check (st.try_inc_spin (), "uncontended spin_lock::try_acquire succeeds");
  check (!st.lock.is_held (), "spin_lock released");

  // Contended try_acquire on spin_lock must fail cleanly without leaking
  // preempt_count.
  {
    kbl::auto_lock<spin_lock> guard (&st.lock);
    check (st.lock.is_held (), "spin_lock held");
    st.touch_spin_via_assert_held ();
    check (preempt_count () == 1, "spin_lock sets preempt_count == 1");
    check (!arch_irqs_disabled (), "spin_lock keeps IRQs enabled");
    check (!probe_contended_spin_try_acquire (&st.lock),
           "contended spin_lock::try_acquire fails");
    check (preempt_count () == 1,
           "failed spin_lock::try_acquire restores preempt_count");
  }
  check (preempt_count () == 0 && can_sleep (),
         "spin_lock release restores THREAD");

  st.inc_irq_guard ();
  {
    arch_irq_state_t saved_state = 0;
    if (st.irq_lock.try_acquire (saved_state))
      {
        st.touch_irq_via_assert_held ();
        check (arch_irqs_disabled (), "irq_spin_lock masks IRQs");
        check (preempt_count () == 1,
               "irq_spin_lock increments preempt_count");

        arch_irq_state_t nested_state = 0;
        check (!probe_contended_irq_try_acquire (&st.irq_lock, nested_state),
               "contended irq_spin_lock::try_acquire fails");
        check (arch_irqs_disabled (),
               "failed irq_spin_lock::try_acquire preserves masked IRQ state");
        check (preempt_count () == 1,
               "failed irq_spin_lock::try_acquire restores preempt_count");

        st.irq_lock.release (saved_state);
      }
    else
      {
        check (false, "uncontended irq_spin_lock::try_acquire failed");
      }
  }
  check (!arch_irqs_disabled () && preempt_count () == 0,
         "irq_spin_lock release restores IRQs and preempt_count");

  // Scheduler / sleep-handoff pattern: outer -> inner (IRQs kept masked across
  // outer release, then restored once on inner release).
  irq_spin_lock outer;
  irq_spin_lock inner;
  const arch_irq_state_t saved = outer.acquire ();
  check (arch_irqs_disabled () && preempt_count () == 1, "outer acquired");

  inner.acquire_irqs_disabled ();
  check (arch_irqs_disabled () && preempt_count () == 2, "inner acquired");

  outer.release_keep_irqs_disabled ();
  check (!outer.is_held (), "outer released");
  check (inner.is_held (), "inner still held");
  check (arch_irqs_disabled (), "IRQs stay disabled after handoff release");
  check (preempt_count () == 1, "preempt_count balanced to 1 after handoff");

  inner.release (saved);
  check (!inner.is_held (), "inner released");
  check (!arch_irqs_disabled () && preempt_count () == 0 && can_sleep (),
         "outer saved IRQ state restored on final release");
}

struct stress_shared
{
  guarded_state state;
  ktl::atomic<uint32_t> ready_workers{ 0 };
  ktl::atomic<bool> go{ false };
  ktl::atomic<uint64_t> tlb_ipis_seen{ 0 };
  uint32_t iters = 0;
};

[[maybe_unused]] stress_shared *g_stress_shared = nullptr;

[[maybe_unused]] void
stress_ipi_handler (cpu_local *, ipi_reason reason)
{
  if (reason == ipi_reason::TLB_SHOOTDOWN && g_stress_shared != nullptr)
    {
      g_stress_shared->tlb_ipis_seen.fetch_add (1, ktl::memory_order_relaxed);
    }
}

struct stress_worker_arg
{
  cpu_id_t cpu_id;
  stress_shared *shared;
};

[[maybe_unused]] void
run_stress_body (cpu_id_t cpu_id, stress_shared *shared)
{
  const cpu_id_t peer = static_cast<cpu_id_t> ((cpu_id + 1) % TEST_CPUS);
  for (uint32_t i = 0; i < shared->iters; ++i)
    {
      shared->state.inc_spin_auto ();
      if (!shared->state.try_inc_spin ())
        {
          shared->state.inc_spin_auto ();
        }

      shared->state.inc_irq_guard ();
      if (!shared->state.try_inc_irq ())
        {
          shared->state.inc_irq_guard ();
        }

      // Periodically send TLB shootdown IPIs while other CPUs contend on
      // spin_lock (verifying IRQs stay serviceable without deadlock).
      if ((i & 63u) == 0 && TEST_CPUS > 1)
        {
          arch_send_ipi (cpu_set::single (peer), ipi_reason::TLB_SHOOTDOWN);
        }
    }
}

[[maybe_unused]] void *
stress_worker_main (void *arg)
{
  auto *w = static_cast<stress_worker_arg *> (arg);
  cpu_local *cpu = cpu_by_id (w->cpu_id);
  arch_set_cur_cpu (cpu);
  cpu->current_task.store (&g_storage[w->cpu_id].task,
                           ktl::memory_order_release);
  g_storage[w->cpu_id].task.curr_cpu.store (w->cpu_id,
                                            ktl::memory_order_release);
  host_enable_irqs ();

  w->shared->ready_workers.fetch_add (1, ktl::memory_order_release);
  while (!w->shared->go.load (ktl::memory_order_acquire))
    {
      arch_pause ();
    }

  run_stress_body (w->cpu_id, w->shared);
  return nullptr;
}

void
test_spin_locks_concurrent ()
{
  if constexpr (TEST_CPUS < 2)
    {
      return;
    }

  stress_shared shared;
  shared.iters = 2000;
  g_stress_shared = &shared;
  host_set_ipi_handler (stress_ipi_handler);

  ktl::array<pthread_t, TEST_CPUS> tids{};
  ktl::array<stress_worker_arg, TEST_CPUS> args{};
  for (size_t i = 1; i < TEST_CPUS; ++i)
    {
      args[i] = { static_cast<cpu_id_t> (i), &shared };
      check (pthread_create (&tids[i], nullptr, stress_worker_main, &args[i])
                 == 0,
             "pthread_create stress_worker_main");
    }

  while (shared.ready_workers.load (ktl::memory_order_acquire)
         < static_cast<uint32_t> (TEST_CPUS - 1))
    {
      arch_pause ();
    }
  shared.go.store (true, ktl::memory_order_release);

  run_stress_body (0, &shared);

  for (size_t i = 1; i < TEST_CPUS; ++i)
    {
      pthread_join (tids[i], nullptr);
    }

  host_set_ipi_handler (nullptr);
  g_stress_shared = nullptr;

  const uint64_t expected
      = static_cast<uint64_t> (TEST_CPUS) * shared.iters * 2;
  {
    kbl::auto_lock<spin_lock> guard (&shared.state.lock);
    check (shared.state.spin_counter == expected,
           "exact spin_lock counter under contention");
  }
  {
    irq_spin_lock_guard guard (&shared.state.irq_lock);
    check (shared.state.irq_counter == expected,
           "exact irq_spin_lock counter under contention");
  }
}

// Grace-period test state for synchronize_preempt ().
[[maybe_unused]] ktl::atomic<bool> g_gp_reader_ready{ false };
[[maybe_unused]] ktl::atomic<bool> g_gp_reader_stop{ false };
[[maybe_unused]] ktl::atomic<uint32_t> g_gp_resched_ipis{ 0 };
// Plain non-atomic flags to prove happens-before under TSan.
[[maybe_unused]] int g_gp_reader_done = 0;

[[maybe_unused]] ktl::atomic<bool> g_gp_offline_ready{ false };
[[maybe_unused]] int g_gp_offline_done = 0;

[[maybe_unused]] void
gp_ipi_handler (cpu_local *self, ipi_reason reason)
{
  if (reason != ipi_reason::RESCHEDULE)
    {
      return;
    }
  if (self->cpu_id == 1)
    {
      g_gp_resched_ipis.fetch_add (1, ktl::memory_order_relaxed);
      // Mirror kernel rule: report quiescent state on IRQ exit ONLY when the
      // interrupted context is preemptible (preempt_count == 0).
      if (preempt_count () == 0)
        {
          self->note_quiescent_state ();
        }
    }
}

[[maybe_unused]] void *
gp_reader_worker (void *)
{
  if constexpr (TEST_CPUS >= 2)
    {
      cpu_local *cpu1 = cpu_by_id (1);
      arch_set_cur_cpu (cpu1);
      cpu1->current_task.store (&g_storage[1].task, ktl::memory_order_release);
      g_storage[1].task.curr_cpu.store (1, ktl::memory_order_release);
      cpu1->state.store (cpu_state::ONLINE, ktl::memory_order_release);
      g_online_cpus.set_bit (1, ktl::memory_order_release);
      host_enable_irqs ();

      // Enter a PREEMPT_DISABLED critical section BEFORE signalling CPU 0 to
      // call synchronize_preempt (). While preempt_count > 0, gp_ipi_handler
      // refuses to report a quiescent state, so synchronize_preempt () MUST
      // wait until we finish writing g_gp_reader_done and exit
      // PREEMPT_DISABLED.
      preempt_disable ();
      g_gp_reader_ready.store (true, ktl::memory_order_release);

      for (int i = 0; i < 200; ++i)
        {
          arch_pause ();
        }
      g_gp_reader_done = 1;
      preempt_enable ();

      // Simulate idle loop: quiescent state is reported when woken by
      // RESCHEDULE IPI from synchronize_preempt ().
      while (!g_gp_reader_stop.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }

      const arch_irq_state_t st = arch_irq_save ();
      g_online_cpus.clear_bit (1, ktl::memory_order_release);
      cpu1->state.store (cpu_state::OFFLINE, ktl::memory_order_release);
      (void)st;
    }
  return nullptr;
}

[[maybe_unused]] void *
gp_offline_worker (void *)
{
  if constexpr (TEST_CPUS >= 3)
    {
      cpu_local *cpu2 = cpu_by_id (2);
      arch_set_cur_cpu (cpu2);
      cpu2->current_task.store (&g_storage[2].task, ktl::memory_order_release);
      g_storage[2].task.curr_cpu.store (2, ktl::memory_order_release);
      cpu2->state.store (cpu_state::ONLINE, ktl::memory_order_release);
      g_online_cpus.set_bit (2, ktl::memory_order_release);
      host_enable_irqs ();

      g_gp_offline_ready.store (true, ktl::memory_order_release);

      for (int i = 0; i < 200; ++i)
        {
          arch_pause ();
        }

      // Transition directly to OFFLINE without advancing qs_count to
      // specifically exercise synchronize_preempt ()'s !is_online (acquire)
      // completion edge and verify happens-before for g_gp_offline_done under
      // TSan.
      g_gp_offline_done = 1;
      (void)arch_irq_save ();
      g_online_cpus.clear_bit (2, ktl::memory_order_release);
      cpu2->state.store (cpu_state::OFFLINE, ktl::memory_order_release);
    }
  return nullptr;
}

void
test_synchronize_preempt ()
{
  // Case A: Single online CPU (self only) returns immediately without deadlock.
  cpu_local *cpu0 = cpu_by_id (0);
  const uint64_t qs_before = cpu0->qs_count.load (ktl::memory_order_acquire);
  synchronize_preempt ();
  check (cpu0->qs_count.load (ktl::memory_order_acquire) == qs_before + 1,
         "synchronize_preempt records self quiescent state");

  if constexpr (TEST_CPUS < 2)
    {
      return;
    }

  // Case B: Online idle CPU woken via RESCHEDULE IPI after exiting
  // PREEMPT_DISABLED critical section.
  host_set_ipi_handler (gp_ipi_handler);
  pthread_t t1{};
  check (pthread_create (&t1, nullptr, gp_reader_worker, nullptr) == 0,
         "pthread_create gp_reader_worker");
  while (!g_gp_reader_ready.load (ktl::memory_order_acquire))
    {
      arch_pause ();
    }

  synchronize_preempt ();
  check (g_gp_reader_done == 1,
         "synchronize_preempt waited for PREEMPT_DISABLED reader");
  check (g_gp_resched_ipis.load (ktl::memory_order_acquire) >= 1,
         "synchronize_preempt nudged idle CPU via RESCHEDULE IPI");

  g_gp_reader_stop.store (true, ktl::memory_order_release);
  pthread_join (t1, nullptr);

  if constexpr (TEST_CPUS >= 3)
    {
      // Case C: Online CPU transitioning OFFLINE satisfies grace period.
      pthread_t t2{};
      check (pthread_create (&t2, nullptr, gp_offline_worker, nullptr) == 0,
             "pthread_create gp_offline_worker");
      while (!g_gp_offline_ready.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }

      synchronize_preempt ();
      check (g_gp_offline_done == 1,
             "synchronize_preempt observed OFFLINE transition happens-before");
      pthread_join (t2, nullptr);
    }

  host_set_ipi_handler (nullptr);
}

} // namespace

int
main ()
{
  test_early_boot_and_context ();
  test_task_struct_and_heuristic ();
  test_lock_basics_and_handoff ();
  test_spin_locks_concurrent ();
  test_synchronize_preempt ();
  printf ("test_spin_lock (MAX_CPUS=%zu, CACHE_LINE_SIZE=%zu): ALL PASSED\n",
          MAX_CPUS, CACHE_LINE_SIZE);
  return 0;
}
