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
// Host concurrency test suite for Lume's Interrupt & IPI subsystem:
// 1. irq_enter/irq_exit nesting depth & sched_preempt_from_irq () rules
// 2. Multi-domain irq_controller registry, configure, affinity, per-CPU hooks
// 3. Edge & Level threaded IRQ state machine + mask-failure FAULT escalation
// 4. Shared IRQ lines + concurrent mid-flight unregister_irq () (zero UAF)
// 5. Level-triggered IRQ storm protection (backoff budget + FAULT isolation)
// 6. Cross-CPU irq_disable_sync/enable/unregister + HARD_IRQ_DIRECT storms
// 7. End-to-end IPI + Timer hardware reprogram integration

#include "arch_host.h"
#include "irq_host.h"
#include "timer_host.h"

#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lume/context.h>
#include <lume/cpu_local.h>
#include <lume/ipi.h>
#include <lume/irq.h>
#include <lume/irq_controller.h>
#include <lume/task.h>
#include <lume/time.h>
#include <lume/timer.h>

struct runqueue
{
  uint64_t dummy = 0;
};
struct tlb_shootdown_slot
{
  uint64_t dummy = 0;
};
struct cpu_asid_state
{
  uint64_t dummy = 0;
};
struct per_cpu_slab_cache
{
  uint64_t dummy = 0;
};

extern atomic_cpu_set g_online_cpus;

namespace
{

constexpr size_t TEST_CPUS = (MAX_CPUS >= 4) ? 4 : MAX_CPUS;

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

// Strong-override observers for weak MI hooks.
ktl::atomic<uint64_t> g_preempt_from_irq_count{ 0 };
ktl::atomic<uint64_t> g_tlb_ipi_count{ 0 };
ktl::atomic<uint64_t> g_icache_ipi_count{ 0 };

// Host IPI bridge forwarding arch_host dispatch into real MI ipi_handle_local.
void
host_ipi_bridge (cpu_local *self, ipi_reason reason)
{
  const uint32_t bit = uint32_t{ 1 } << static_cast<uint32_t> (reason);
  self->ipi_pending.fetch_or (bit, ktl::memory_order_release);
  ipi_handle_local ();
}

void
init_test_cpus ()
{
  cpu_init_boot ();
  for (size_t i = 0; i < TEST_CPUS; ++i)
    {
      g_bundles[i].task.preempt_count = 0;
      g_bundles[i].task.curr_cpu.store (static_cast<cpu_id_t> (i),
                                        ktl::memory_order_release);
      timer_init_queue (&g_bundles[i].tq, static_cast<cpu_id_t> (i));

      const cpu_subsystems subs{
        .idle_task = &g_bundles[i].task,
        .rq = &g_bundles[i].rq,
        .tlb_slot = &g_bundles[i].tlb,
        .timer_q = &g_bundles[i].tq,
        .asid_state = &g_bundles[i].asid,
        .slab_cache = &g_bundles[i].slab,
      };
      if (i == 0)
        {
          cpu_publish_registered (cpu_by_id (0), subs);
        }
      else
        {
          (void)cpu_register_ap (subs);
        }

      cpu_local *c = cpu_by_id (static_cast<cpu_id_t> (i));
      c->current_task.store (&g_bundles[i].task, ktl::memory_order_release);
      if (i == 0)
        {
          c->state.store (cpu_state::ONLINE, ktl::memory_order_release);
          g_online_cpus.set_bit (0, ktl::memory_order_seq_cst);
        }
      timer_set_accepting (&g_bundles[i].tq, true);
    }

  host_set_ipi_handler (host_ipi_bridge);
  // Route spawned irq/<n> threads to CPU 1 when SMP is available so CPU 0's
  // task_struct::preempt_count is never shared with irq/<n> threads.
  host_irq_set_worker_cpu ((TEST_CPUS >= 2) ? 1 : 0);
  host_enable_irqs ();
}

[[maybe_unused]] void
set_cpu_online (cpu_id_t cid, bool online)
{
  if (online)
    {
      cpu_by_id (cid)->state.store (cpu_state::ONLINE,
                                    ktl::memory_order_release);
      g_online_cpus.set_bit (cid, ktl::memory_order_seq_cst);
    }
  else
    {
      cpu_by_id (cid)->state.store (cpu_state::OFFLINE,
                                    ktl::memory_order_release);
      g_online_cpus.clear_bit (cid, ktl::memory_order_seq_cst);
    }
}

// ---- Suite 1: irq_enter / irq_exit nesting and preempt-on-exit rules ----

void
test_irq_enter_exit_and_preempt ()
{
  g_preempt_from_irq_count.store (0, ktl::memory_order_release);
  cpu_by_id (0)->resched_flags.store (0, ktl::memory_order_release);

  {
    const arch_irq_state_t st = arch_irq_save ();
    irq_enter ();
    check (in_hard_irq () && arch_cur_irq_depth () == 1,
           "irq_enter sets irq_depth == 1");

    // Nested IRQ must NOT trigger sched_preempt_from_irq on inner exit.
    cur_cpu ()->resched_flags.store (
        static_cast<uint32_t> (resched_bits::PREEMPT),
        ktl::memory_order_release);
    irq_enter ();
    check (arch_cur_irq_depth () == 2, "nested irq_depth == 2");
    irq_exit (/*prev_irqs_enabled=*/true);
    check (g_preempt_from_irq_count.load (ktl::memory_order_acquire) == 0,
           "nested irq_exit did not preempt");

    // Outermost exit with prev_irqs_enabled == false must NOT preempt.
    irq_exit (/*prev_irqs_enabled=*/false);
    check (!in_hard_irq (), "outermost irq_exit cleared irq_depth");
    check (g_preempt_from_irq_count.load (ktl::memory_order_acquire) == 0,
           "irq_exit with prev_irqs_enabled==false did not preempt");

    // Outermost exit with preempt_count > 0 must NOT preempt.
    preempt_disable ();
    irq_enter ();
    irq_exit (/*prev_irqs_enabled=*/true);
    check (g_preempt_from_irq_count.load (ktl::memory_order_acquire) == 0,
           "irq_exit with preempt_count>0 did not preempt");
    preempt_enable_no_resched ();

    // Outermost exit with prev_irqs_enabled && preempt_count==0 &&
    // resched_flags!=0 MUST trigger sched_preempt_from_irq ().
    irq_enter ();
    irq_exit (/*prev_irqs_enabled=*/true);
    check (g_preempt_from_irq_count.load (ktl::memory_order_acquire) == 1,
           "irq_exit triggered sched_preempt_from_irq");

    cur_cpu ()->resched_flags.store (0, ktl::memory_order_release);
    arch_irq_restore (st);
  }
}

// ---- Suite 2: Multi-domain controller registry, configure, affinity ----

void
test_controller_registry_and_config ()
{
  host_pic pic0;
  host_pic pic1;
  host_pic pic_overlap;

  check (host_pic_init (&pic0, "pic0", 0, 32) == LX_OK,
         "register pic0 [0..31]");
  check (host_pic_init (&pic1, "pic1", 32, 32) == LX_OK,
         "register pic1 [32..63]");
  check (host_pic_init (&pic_overlap, "overlap", 16, 32)
             == LX_ERR_ALREADY_EXISTS,
         "overlapping controller domain rejected");

  check (irq_lookup_controller (5) == &pic0, "irq 5 maps to pic0");
  check (irq_lookup_controller (40) == &pic1, "irq 40 maps to pic1");
  check (irq_lookup_controller (100) == nullptr, "unmapped irq returns null");

  check (irq_configure (40, irq_trigger_mode::LEVEL, irq_polarity::LOW)
             == LX_OK,
         "irq_configure succeeded");
  check (pic1.lines[8].trigger.load (ktl::memory_order_acquire)
             == static_cast<uint8_t> (irq_trigger_mode::LEVEL),
         "controller received LEVEL mode");
  check (pic1.lines[8].polarity.load (ktl::memory_order_acquire)
             == static_cast<uint8_t> (irq_polarity::LOW),
         "controller received LOW polarity");

  const cpu_set target = cpu_set::single ((TEST_CPUS >= 2) ? 1 : 0);
  check (irq_set_affinity (40, target) == LX_OK, "irq_set_affinity succeeded");
  check (pic1.lines[8].affinity == target, "controller stored affinity");

  irq_init_controllers_percpu ();
  irq_shutdown_controllers_percpu ();
  check (pic0.init_cpu_count.load (ktl::memory_order_acquire) == 1
             && pic1.init_cpu_count.load (ktl::memory_order_acquire) == 1,
         "per-CPU init_cpu fanned out to both controllers");
  check (pic0.shutdown_cpu_count.load (ktl::memory_order_acquire) == 1
             && pic1.shutdown_cpu_count.load (ktl::memory_order_acquire) == 1,
         "per-CPU shutdown_cpu fanned out to both controllers");

  host_pic_teardown (&pic1);
  host_pic_teardown (&pic0);
}

// ---- Suite 3: Edge & Level threaded IRQ state machine + mask-fail FAULT ----

struct edge_ctx
{
  ktl::atomic<uint32_t> handled{ 0 };
};

struct level_ctx
{
  ktl::atomic<int> pending_events{ 0 };
  ktl::atomic<uint32_t> drain_calls{ 0 };
};

void
test_edge_and_level_threaded_irqs ()
{
  if constexpr (TEST_CPUS >= 2)
    {
      host_pic pic;
      check (host_pic_init (&pic, "threaded-pic", 0, 16) == LX_OK,
             "init threaded-pic");

      // 3a. Edge-triggered line.
      edge_ctx ectx;
      irq_action eact{};
      eact.name = "edge-dev";
      eact.handler = [&ectx] (uint32_t) noexcept
        {
          check (can_sleep (), "THREADED edge handler runs in THREAD context");
          ectx.handled.fetch_add (1, ktl::memory_order_acq_rel);
          return irq_return::HANDLED;
        };

      check (irq_configure (2, irq_trigger_mode::EDGE, irq_polarity::HIGH)
                 == LX_OK,
             "configure edge irq 2");
      check (irq_register (2, &eact, irq_mode::THREADED) == LX_OK,
             "register edge irq 2");
      check (pic.lines[2].enabled.load (ktl::memory_order_acquire)
                 && !pic.lines[2].masked.load (ktl::memory_order_acquire),
             "edge irq 2 enabled and unmasked");

      for (int i = 0; i < 20; ++i)
        {
          const uint32_t before
              = ectx.handled.load (ktl::memory_order_acquire);
          host_irq_inject_on_current_cpu (&pic, 2);
          while (ectx.handled.load (ktl::memory_order_acquire) == before)
            {
              sched_yield ();
            }
        }
      check (pic.lines[2].eoi_count.load (ktl::memory_order_acquire) == 20,
             "edge irq 2 issued 20 EOIs");
      check (irq_unregister (2, &eact) == LX_OK, "unregister edge irq 2");

      // 3b. Level-triggered line with multi-event re-assertion before unmask.
      level_ctx lctx;
      irq_action lact{};
      lact.name = "level-dev";
      lact.handler = [&lctx] (uint32_t) noexcept
        {
          check (can_sleep (),
                 "THREADED level handler runs in THREAD context");
          lctx.drain_calls.fetch_add (1, ktl::memory_order_acq_rel);
          if (lctx.pending_events.load (ktl::memory_order_acquire) > 0)
            {
              lctx.pending_events.fetch_sub (1, ktl::memory_order_acq_rel);
              return irq_return::HANDLED;
            }
          return irq_return::NONE;
        };
      lact.device_irq_asserted = [&lctx] () noexcept
        { return lctx.pending_events.load (ktl::memory_order_acquire) > 0; };

      check (irq_configure (3, irq_trigger_mode::LEVEL, irq_polarity::LOW)
                 == LX_OK,
             "configure level irq 3");
      check (irq_register (3, &lact, irq_mode::THREADED) == LX_OK,
             "register level irq 3");

      // Device asserts 3 consecutive events -> 1 hardware IRQ should mask line,
      // drain all 3 via device_irq_asserted () re-check, then unmask once!
      const uint64_t unmasks_before
          = pic.lines[3].unmask_count.load (ktl::memory_order_acquire);
      lctx.pending_events.store (3, ktl::memory_order_release);
      host_irq_inject_on_current_cpu (&pic, 3);

      while (lctx.pending_events.load (ktl::memory_order_acquire) > 0
             || pic.lines[3].masked.load (ktl::memory_order_acquire))
        {
          sched_yield ();
        }
      check (lctx.drain_calls.load (ktl::memory_order_acquire) == 3,
             "level irq drained all 3 events before unmask");
      check (pic.lines[3].mask_count.load (ktl::memory_order_acquire) == 1,
             "level irq masked once in top-half");
      check (pic.lines[3].unmask_count.load (ktl::memory_order_acquire)
                 == unmasks_before + 1,
             "level irq unmasked once after quiescent");

      // 3c. Mask-failure in top-half immediately escalates to FAULT | DISABLED.
      pic.lines[3].fail_mask.store (true, ktl::memory_order_release);
      host_irq_inject_on_current_cpu (&pic, 3);
      check (irq_get_desc (3)->has_any_state (irq_state_bits::FAULT),
             "mask failure tripped FAULT");
      check (irq_enable (3) == LX_ERR_BAD_STATE,
             "irq_enable refuses to re-enable FAULT line");

      check (irq_unregister (3, &lact) == LX_OK, "unregister level irq 3");
      host_pic_teardown (&pic);
    }
}

// ---- Suite 4: Shared IRQ lines + concurrent mid-flight unregister ----

struct shared_dev_ctx
{
  ktl::atomic<bool> in_handler{ false };
  ktl::atomic<bool> release_handler{ false };
  ktl::atomic<uint32_t> calls{ 0 };
  int plain_state = 0; // Non-atomic: proves happens-before on unregister!
};

void
test_shared_irq_and_concurrent_unregister ()
{
  if constexpr (TEST_CPUS >= 2)
    {
      host_pic pic;
      check (host_pic_init (&pic, "shared-pic", 0, 16) == LX_OK,
             "init shared-pic");
      check (irq_configure (5, irq_trigger_mode::LEVEL, irq_polarity::HIGH)
                 == LX_OK,
             "configure shared irq 5");

      shared_dev_ctx ctx_a;
      irq_action act_a{};
      act_a.name = "dev-a";
      act_a.handler = [&ctx_a] (uint32_t) noexcept
        {
          ctx_a.calls.fetch_add (1, ktl::memory_order_acq_rel);
          return irq_return::HANDLED;
        };
      act_a.shared = true;

      // Non-shared registration onto an already-shared line must fail.
      irq_action bad_exclusive{};
      bad_exclusive.name = "exclusive";
      bad_exclusive.handler = [&ctx_a] (uint32_t) noexcept
        {
          ctx_a.calls.fetch_add (1, ktl::memory_order_acq_rel);
          return irq_return::HANDLED;
        };
      bad_exclusive.shared = false;

      check (irq_register (5, &act_a, irq_mode::THREADED) == LX_OK,
             "register shared action A");
      check (irq_register (5, &bad_exclusive, irq_mode::THREADED)
                 == LX_ERR_ALREADY_EXISTS,
             "exclusive action rejected on shared line");

      // Scope-allocated action B destroyed immediately after irq_unregister ()
      // returns while its handler was actively executing!
      {
        shared_dev_ctx ctx_b;
        irq_action act_b{};
        act_b.name = "dev-b";
        act_b.handler = [&ctx_b] (uint32_t) noexcept
          {
            ctx_b.in_handler.store (true, ktl::memory_order_release);
            while (!ctx_b.release_handler.load (ktl::memory_order_acquire))
              {
                sched_yield ();
              }
            ctx_b.plain_state = 99;
            ctx_b.calls.fetch_add (1, ktl::memory_order_acq_rel);
            return irq_return::HANDLED;
          };
        act_b.shared = true;

        check (irq_register (5, &act_b, irq_mode::THREADED) == LX_OK,
               "register shared action B");

        host_irq_inject_on_current_cpu (&pic, 5);
        while (!ctx_b.in_handler.load (ktl::memory_order_acquire))
          {
            sched_yield ();
          }

        // Release handler B shortly after irq_unregister (5, &act_b) enters.
        pthread_t releaser{};
        check (pthread_create (
                   &releaser, nullptr,
                   [] (void *arg) -> void *
                     {
                       auto *c = static_cast<shared_dev_ctx *> (arg);
                       for (int i = 0; i < 200; ++i)
                         {
                           arch_pause ();
                         }
                       c->release_handler.store (true,
                                                 ktl::memory_order_release);
                       return nullptr;
                     },
                   &ctx_b)
                   == 0,
               "pthread_create shared releaser");

        check (irq_unregister (5, &act_b) == LX_OK,
               "unregister shared action B while in flight");
        // Verify happens-before: plain_state == 99 is visible before B & ctx_b
        // leave scope and get destroyed (ASan + TSan UAF proof).
        check (ctx_b.plain_state == 99,
               "unregister waited for in-flight shared action B");
        pthread_join (releaser, nullptr);
      }

      // Action A must still be active and servicing IRQs cleanly.
      const uint32_t a_before = ctx_a.calls.load (ktl::memory_order_acquire);
      host_irq_inject_on_current_cpu (&pic, 5);
      while (ctx_a.calls.load (ktl::memory_order_acquire) == a_before)
        {
          sched_yield ();
        }

      check (irq_unregister (5, &act_a) == LX_OK,
             "unregister last shared action A");
      host_pic_teardown (&pic);
    }
}

// ---- Suite 5: Level-triggered IRQ storm protection ----

void
test_level_irq_storm_protection ()
{
  if constexpr (TEST_CPUS >= 2)
    {
      host_pic pic;
      check (host_pic_init (&pic, "storm-pic", 0, 8) == LX_OK,
             "init storm-pic");
      check (irq_configure (4, irq_trigger_mode::LEVEL, irq_polarity::HIGH)
                 == LX_OK,
             "configure storm irq 4");
      host_irq_reset_backoff_count ();

      irq_action act{};
      act.name = "stuck-dev";
      act.handler = [] (uint32_t) noexcept { return irq_return::HANDLED; };
      act.device_irq_asserted = [] () noexcept { return true; };

      check (irq_register (4, &act, irq_mode::THREADED) == LX_OK,
             "register stuck irq 4");
      host_irq_inject_on_current_cpu (&pic, 4);

      irq_desc *desc = irq_get_desc (4);
      while (!desc->has_any_state (irq_state_bits::FAULT))
        {
          sched_yield ();
        }

      check (host_irq_backoff_count () >= IRQ_STORM_LIMIT - 1,
             "storm backed off before permanent FAULT escalation");
      check (pic.lines[4].masked.load (ktl::memory_order_acquire)
                 && !pic.lines[4].enabled.load (ktl::memory_order_acquire),
             "storm line permanently masked and disabled");
      check (irq_enable (4) == LX_ERR_BAD_STATE,
             "FAULT storm line can never be re-enabled");

      check (irq_unregister (4, &act) == LX_OK, "unregister storm irq 4");
      host_pic_teardown (&pic);
    }
}

// ---- Suite 6: Cross-CPU disable_irq_sync + HARD_IRQ_DIRECT storm ----

struct hammer_ctx
{
  host_pic *pic = nullptr;
  uint32_t hwirq = 0;
  ktl::atomic<bool> ready{ false };
  ktl::atomic<bool> stop{ false };
};

[[maybe_unused]] void *
irq_hammer_worker (void *arg)
{
  auto *h = static_cast<hammer_ctx *> (arg);
  arch_set_cur_cpu (cpu_by_id (1));
  host_enable_irqs ();
  h->ready.store (true, ktl::memory_order_release);

  while (!h->stop.load (ktl::memory_order_acquire))
    {
      host_irq_inject_on_current_cpu (h->pic, h->hwirq);
      // Advance quiescent state so synchronize_preempt () completes promptly.
      const arch_irq_state_t st = arch_irq_save ();
      cur_cpu ()->note_quiescent_state ();
      arch_irq_restore (st);
      arch_pause ();
    }
  return nullptr;
}

struct direct_ctx
{
  ktl::atomic<bool> allow_handle{ true };
  uint64_t plain_counter = 0; // Guarded externally by disable_irq_sync ()!
};

void
test_disable_sync_and_direct_irq_storm ()
{
  if constexpr (TEST_CPUS >= 2)
    {
      host_pic pic;
      check (host_pic_init (&pic, "direct-pic", 0, 8) == LX_OK,
             "init direct-pic");
      check (irq_configure (6, irq_trigger_mode::EDGE, irq_polarity::HIGH)
                 == LX_OK,
             "configure direct irq 6");

      direct_ctx dctx;
      irq_action dact{};
      dact.name = "direct-dev";
      dact.handler = [&dctx] (uint32_t) noexcept
        {
          check (in_hard_irq (),
                 "HARD_IRQ_DIRECT handler runs inside HARD_IRQ");
          if (!dctx.allow_handle.load (ktl::memory_order_acquire))
            {
              return irq_return::NONE;
            }
          dctx.plain_counter++;
          return irq_return::HANDLED;
        };
      check (irq_register (6, &dact, irq_mode::HARD_IRQ_DIRECT) == LX_OK,
             "register HARD_IRQ_DIRECT irq 6");

      // Bring CPU 1 ONLINE so synchronize_preempt () genuinely waits for CPU 1
      // to exit in-flight HARD_IRQ top halves and advance qs_count!
      set_cpu_online (1, true);

      hammer_ctx hctx{ &pic, 6, {}, {} };
      pthread_t htid{};
      check (pthread_create (&htid, nullptr, irq_hammer_worker, &hctx) == 0,
             "pthread_create irq_hammer_worker");
      while (!hctx.ready.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }

      // Let CPU 1 hammer IRQ 6 briefly, then synchronously disable it!
      for (int i = 0; i < 200; ++i)
        {
          arch_pause ();
        }
      irq_disable_sync (6);

      // Read plain_counter twice across pauses: MUST NOT mutate while disabled!
      const uint64_t snap1 = dctx.plain_counter;
      for (int i = 0; i < 300; ++i)
        {
          arch_pause ();
        }
      const uint64_t snap2 = dctx.plain_counter;
      check (snap1 == snap2,
             "irq_disable_sync stopped all in-flight and new direct IRQs");

      // Re-enable, then switch handler to unhandled -> must trip FAULT storm!
      check (irq_enable (6) == LX_OK, "irq_enable re-enabled irq 6");
      dctx.allow_handle.store (false, ktl::memory_order_release);

      irq_desc *desc = irq_get_desc (6);
      while (!desc->has_any_state (irq_state_bits::FAULT))
        {
          sched_yield ();
        }

      check (irq_unregister (6, &dact) == LX_OK,
             "unregister direct irq 6 while CPU 1 hammering");

      hctx.stop.store (true, ktl::memory_order_release);
      pthread_join (htid, nullptr);
      set_cpu_online (1, false);

      host_pic_teardown (&pic);
    }
}

// ---- Suite 7: End-to-end IPI + Timer hardware reprogram integration ----

struct ipi_target_ctx
{
  ktl::atomic<bool> ready{ false };
  ktl::atomic<bool> stop{ false };
};

[[maybe_unused]] void *
ipi_receiver_worker (void *arg)
{
  auto *c = static_cast<ipi_target_ctx *> (arg);
  arch_set_cur_cpu (cpu_by_id (1));
  host_enable_irqs ();
  c->ready.store (true, ktl::memory_order_release);

  while (!c->stop.load (ktl::memory_order_acquire))
    {
      // arch_pause () drains ipi_pending via host_ipi_bridge ->
      // ipi_handle_local ()!
      arch_pause ();
    }
  return nullptr;
}

void
test_ipi_timer_reprogram_and_dispatch ()
{
  if constexpr (TEST_CPUS >= 2)
    {
      {
        const arch_irq_state_t st = arch_irq_save ();
        host_timer_use_virtual_clock (0);
        time_init_early (1'000'000ULL, 0); // 1 tick == 1000 ns
        arch_irq_restore (st);
      }

      set_cpu_online (1, true);
      ipi_target_ctx ictx;
      pthread_t tid{};
      check (pthread_create (&tid, nullptr, ipi_receiver_worker, &ictx) == 0,
             "pthread_create ipi_receiver_worker");
      while (!ictx.ready.load (ktl::memory_order_acquire))
        {
          arch_pause ();
        }

      // Force CPU 0 non-accepting so timers arm remotely onto CPU 1 and trigger
      // RESCHEDULE IPI -> ipi_handle_local () -> timer_reprogram_local_hw ()!
      timer_set_accepting (&g_bundles[0].tq, false);
      timer t_late;
      timer t_early;
      t_late.set_oneshot (
          50 * NSEC_PER_MSEC, [] (timer *, time_ns_t, void *) noexcept {},
          nullptr);
      while (host_timer_hw_deadline (1) != 50'000)
        {
          sched_yield ();
        }

      // Now arm an EARLIER timer (10 ms) remotely -> CPU 1's hardware
      // comparator MUST advance from 50,000 ticks to 10,000 ticks via IPI!
      t_early.set_oneshot (
          10 * NSEC_PER_MSEC, [] (timer *, time_ns_t, void *) noexcept {},
          nullptr);
      while (host_timer_hw_deadline (1) != 10'000)
        {
          sched_yield ();
        }

      // Also verify TLB_SHOOTDOWN and SYNC_ICACHE IPI delivery to CPU 1.
      const uint64_t tlb_before
          = g_tlb_ipi_count.load (ktl::memory_order_acquire);
      const uint64_t ic_before
          = g_icache_ipi_count.load (ktl::memory_order_acquire);
      const uint64_t host_ic_before = host_icache_sync_count ();

      ipi_send_cpu (1, ipi_reason::TLB_SHOOTDOWN);
      ipi_send_cpu (1, ipi_reason::SYNC_ICACHE);
      while (g_tlb_ipi_count.load (ktl::memory_order_acquire) == tlb_before
             || g_icache_ipi_count.load (ktl::memory_order_acquire)
                    == ic_before)
        {
          sched_yield ();
        }
      check (host_icache_sync_count () > host_ic_before,
             "SYNC_ICACHE IPI executed arch_sync_icache_local ()");

      check (t_early.cancel () && t_late.cancel (),
             "canceled remote timers cleanly");
      ictx.stop.store (true, ktl::memory_order_release);
      pthread_join (tid, nullptr);
      set_cpu_online (1, false);
      timer_set_accepting (&g_bundles[0].tq, true);
    }
}

// ---- Suite 8: Registration rollback, unmask fault escalation, re-register ---

void
test_error_rollback_and_reregister ()
{
  host_pic pic{};
  check (host_pic_init (&pic, "rb-pic", 0, 16) == LX_OK,
         "register rb-pic [0..15]");

  // 8a. irq_spawn_thread () failure must propagate status and cleanly roll back
  // action + thread_alive so a subsequent registration succeeds.
  {
    host_irq_set_spawn_fail (LX_ERR_NO_MEMORY);
    irq_action act{};
    act.name = "spawn-fail";
    act.handler = [] (uint32_t) noexcept { return irq_return::HANDLED; };
    check (irq_register (7, &act, irq_mode::THREADED) == LX_ERR_NO_MEMORY,
           "spawn failure returns LX_ERR_NO_MEMORY");
    check (!act.in_container (), "spawn failure unlinked irq_action");
    check (!irq_get_desc (7)->thread_alive.load (ktl::memory_order_acquire),
           "spawn failure cleared thread_alive");
    host_irq_set_spawn_fail (LX_OK);
  }

  // 8b-8d spawn irq/<n> worker threads bound to CPU 1, so require >= 2 CPUs on
  // the host simulator (no OS scheduler multiplexing two pthreads on CPU 0).
  if constexpr (TEST_CPUS >= 2)
    {
      // 8b. controller enable_line / unmask failure on first registration must
      // tear down the spawned IRQ thread and unlink action cleanly.
      {
        pic.lines[7].fail_enable.store (true, ktl::memory_order_release);
        irq_action act{};
        act.name = "enable-fail";
        act.handler = [] (uint32_t) noexcept { return irq_return::HANDLED; };
        check (irq_register (7, &act, irq_mode::THREADED) == LX_ERR_IO,
               "enable_line failure returns LX_ERR_IO");
        check (!act.in_container (),
               "enable_line failure unlinked irq_action");
        check (
            !irq_get_desc (7)->thread_alive.load (ktl::memory_order_acquire),
            "enable_line failure stopped spawned IRQ thread");
        pic.lines[7].fail_enable.store (false, ktl::memory_order_release);

        // Retry registration after clearing fault injection: must succeed
        // cleanly.
        check (irq_register (7, &act, irq_mode::THREADED) == LX_OK,
               "re-register after rollback succeeds");

        // 8c. irq_enable () failure on unmask restores IRQ_DISABLED.
        irq_disable_sync (7);
        pic.lines[7].fail_unmask.store (true, ktl::memory_order_release);
        check (irq_enable (7) == LX_ERR_IO,
               "irq_enable propagates unmask error");
        check (irq_get_desc (7)->has_any_state (irq_state_bits::DISABLED),
               "failed irq_enable restores IRQ_DISABLED");
        pic.lines[7].fail_unmask.store (false, ktl::memory_order_release);
        check (irq_enable (7) == LX_OK,
               "irq_enable succeeds once unmask works");
        check (irq_unregister (7, &act) == LX_OK,
               "unregister after rollback test");
      }

      // 8d. Level-triggered unmask failure inside irq_thread_loop () escalates
      // to FAULT | DISABLED.
      {
        check (irq_configure (8, irq_trigger_mode::LEVEL, irq_polarity::HIGH)
                   == LX_OK,
               "configure irq 8 level");
        ktl::atomic<uint32_t> calls{ 0 };
        irq_action act{};
        act.name = "unmask-fail";
        act.handler = [&calls] (uint32_t) noexcept
          {
            calls.fetch_add (1, ktl::memory_order_release);
            return irq_return::HANDLED;
          };
        check (irq_register (8, &act, irq_mode::THREADED) == LX_OK,
               "register level irq 8");
        pic.lines[8].fail_unmask.store (true, ktl::memory_order_release);
        host_irq_inject_on_current_cpu (&pic, 8);
        while (!irq_get_desc (8)->has_any_state (irq_state_bits::FAULT))
          {
            sched_yield ();
          }
        check (calls.load (ktl::memory_order_acquire) == 1,
               "level handler ran once before unmask failure");
        check (irq_enable (8) == LX_ERR_BAD_STATE,
               "irq_enable rejects FAULT line after unmask failure");
        pic.lines[8].fail_unmask.store (false, ktl::memory_order_release);
        check (irq_unregister (8, &act) == LX_OK, "unregister faulted irq 8");
      }
    }

  // 8e. Controller unregister + re-register on the same IRQ range (verifies
  // lazy_init action list construct/destroy symmetry).
  host_pic_teardown (&pic);
  check (host_pic_init (&pic, "rb-pic-rebound", 0, 16) == LX_OK,
         "re-register controller on previously unbound IRQ range");
  {
    irq_action act{};
    act.name = "rebound-act";
    act.handler = [] (uint32_t) noexcept { return irq_return::HANDLED; };
    check (irq_register (0, &act, irq_mode::HARD_IRQ_DIRECT) == LX_OK,
           "register on rebound controller");
    check (irq_unregister (0, &act) == LX_OK,
           "unregister on rebound controller");
  }
  host_pic_teardown (&pic);
}

// =========================================================================
// Suite 9: Hotplug IRQ migration, per-CPU suspend/resume, and MI MSI routing
// =========================================================================
void
test_hotplug_migration_suspend_and_msi ()
{
  arch_set_cur_cpu (cpu_by_id (0));
  host_enable_irqs ();

  host_pic wired{};
  host_pic msi{};
  msi.msi_enabled.store (true, ktl::memory_order_release);

  check (!irq_msi_is_supported (),
         "no MSI support before MSI controller registered");
  check (irq_msi_alloc_block (4, true).error_value () == LX_ERR_NOT_SUPPORTED,
         "msi_alloc_block returns NOT_SUPPORTED with no MSI controller");

  check (host_pic_init (&wired, "wired-pic", 0, 16) == LX_OK,
         "register wired pic");
  check (host_pic_init (&msi, "msi-pic", 32, 16) == LX_OK, "register msi pic");

  // 9a. Per-CPU suspend/resume broadcast across all registered domains.
  {
    const arch_irq_state_t f = arch_irq_save ();
    check (irq_suspend_controllers_percpu () == LX_OK,
           "irq_suspend_controllers_percpu succeeds");
    check (irq_resume_controllers_percpu () == LX_OK,
           "irq_resume_controllers_percpu succeeds");
    arch_irq_restore (f);
    check (wired.suspend_cpu_count.load (ktl::memory_order_acquire) == 1,
           "wired pic suspend_cpu invoked");
    check (wired.resume_cpu_count.load (ktl::memory_order_acquire) == 1,
           "wired pic resume_cpu invoked");
    check (msi.suspend_cpu_count.load (ktl::memory_order_acquire) == 1,
           "msi pic suspend_cpu invoked");
    check (msi.resume_cpu_count.load (ktl::memory_order_acquire) == 1,
           "msi pic resume_cpu invoked");
  }

  // 9b. MI MSI allocation, per-vector mask/unmask, and release.
  {
    check (irq_msi_is_supported (), "MSI supported after registering msi-pic");
    auto res = irq_msi_alloc_block (4, true);
    check (res.is_ok (), "irq_msi_alloc_block (4) succeeds");
    irq_msi_block block = res.value ();
    check (block.allocated && block.num_irqs == 4 && block.base_irq == 32
               && block.is_msix,
           "allocated MSI block fields match");
    check (irq_msi_mask_unmask (&block, 2, false) == LX_OK,
           "irq_msi_mask_unmask unmask succeeds");
    check (!msi.lines[2].masked.load (ktl::memory_order_acquire),
           "MSI line 2 unmasked");
    check (irq_msi_mask_unmask (&block, 2, true) == LX_OK,
           "irq_msi_mask_unmask mask succeeds");
    check (msi.lines[2].masked.load (ktl::memory_order_acquire),
           "MSI line 2 masked");
    irq_msi_free_block (&block);
    check (!block.allocated, "irq_msi_free_block clears allocated");
  }

  // 9c. CPU hotplug IRQ migration.
  check (irq_migrate_off_cpu (static_cast<cpu_id_t> (MAX_CPUS))
             == LX_ERR_INVALID_ARGS,
         "irq_migrate_off_cpu rejects invalid cpu_id");

  if constexpr (TEST_CPUS >= 2)
    {
      // Pin IRQ 1 solely to CPU 1, IRQ 2 to {0, 1}, and IRQ 3 solely to CPU 0.
      check (irq_set_affinity (1, cpu_set::single (1)) == LX_OK,
             "pin irq 1 to cpu 1");
      cpu_set both{};
      both.set (0);
      both.set (1);
      check (irq_set_affinity (2, both) == LX_OK, "pin irq 2 to {0, 1}");
      check (irq_set_affinity (3, cpu_set::single (0)) == LX_OK,
             "pin irq 3 to cpu 0");

      check (irq_migrate_off_cpu (1) == LX_OK,
             "irq_migrate_off_cpu (1) succeeds");

      check (!wired.lines[1].affinity.test (1)
                 && wired.lines[1].affinity.test (0),
             "single-CPU irq 1 migrated off cpu 1 to online cpu 0");
      check (!wired.lines[2].affinity.test (1)
                 && wired.lines[2].affinity.test (0),
             "multi-CPU irq 2 dropped cpu 1 and kept cpu 0");
      check (wired.lines[3].affinity.test (0)
                 && !wired.lines[3].affinity.test (1),
             "irq 3 remained pinned to cpu 0");
    }
  else
    {
      // Single-CPU configuration: migrating off the only online CPU fails.
      check (irq_migrate_off_cpu (0) == LX_ERR_BAD_STATE,
             "irq_migrate_off_cpu rejects migrating off the last online CPU");
    }

  host_pic_teardown (&msi);
  host_pic_teardown (&wired);
}

} // namespace

// Strong overrides of weak hooks observed by Suite 1 and Suite 7.
void
sched_preempt_from_irq () noexcept
{
  g_preempt_from_irq_count.fetch_add (1, ktl::memory_order_release);
}

void
pmap_tlb_shootdown_ipi () noexcept
{
  g_tlb_ipi_count.fetch_add (1, ktl::memory_order_release);
}

void
pmap_sync_icache_ipi () noexcept
{
  g_icache_ipi_count.fetch_add (1, ktl::memory_order_release);
}

int
main ()
{
  init_test_cpus ();
  test_irq_enter_exit_and_preempt ();
  test_controller_registry_and_config ();
  test_edge_and_level_threaded_irqs ();
  test_shared_irq_and_concurrent_unregister ();
  test_level_irq_storm_protection ();
  test_disable_sync_and_direct_irq_storm ();
  test_ipi_timer_reprogram_and_dispatch ();
  test_error_rollback_and_reregister ();
  test_hotplug_migration_suspend_and_msi ();

  printf ("test_irq (MAX_CPUS=%zu, TEST_CPUS=%zu): ALL PASS\n", MAX_CPUS,
          TEST_CPUS);
  return 0;
}
