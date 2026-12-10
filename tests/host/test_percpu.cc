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
// Host concurrency and layout tests for Layer 1 Per-CPU infrastructure.

#include "arch_host.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lume/cpu_local.h>
#include <lume/cpu_set.h>

// Opaque dummy storage for testing subsystem pointer publication.
struct task_struct
{
  uint32_t id = 0;
};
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

void
test_bit_set_words ()
{
  kbl::bit_set<65> bs;
  static_assert (kbl::bit_set<1>::word_count () == 1);
  static_assert (kbl::bit_set<64>::word_count () == 1);
  static_assert (kbl::bit_set<65>::word_count () == 2);
  static_assert (kbl::bit_set<128>::word_count () == 2);

  // Tail word must be masked to bit 0 only for N = 65.
  bs.set_word (1, ~uint64_t{ 0 });
  check (bs.word (1) == 1u, "tail word masking on N=65");
  check (bs.test (64), "bit 64 set");
  check (bs.count () == 1, "count == 1");
}

void
test_cpu_set_basics ()
{
  cpu_set s;
  check (s.empty () && !s.any () && !s.find_first ().has_value (),
         "empty cpu_set");

  s.set (0);
  if constexpr (MAX_CPUS > 1)
    {
      s.set (static_cast<cpu_id_t> (MAX_CPUS - 1));
    }
  check (s.any () && !s.empty (), "non-empty cpu_set");
  check (s.find_first () == 0u, "find_first == 0");

  size_t seen = 0;
  cpu_id_t prev = 0;
  s.for_each (
      [&] (cpu_id_t id) noexcept
        {
          if (seen > 0)
            {
              check (id > prev, "for_each ascending order");
            }
          prev = id;
          seen++;
        });
  check (seen == s.count (), "for_each visited all bits");

  cpu_set w = s.without (0);
  check (!w.test (0), "without cleared bit 0");
  check (s.test (0), "without did not mutate original");
}

struct atomic_stress_ctx
{
  atomic_cpu_set *set;
  cpu_id_t cpu;
  int iters;
};

void *
atomic_stress_worker (void *arg)
{
  auto *ctx = static_cast<atomic_stress_ctx *> (arg);
  for (int i = 0; i < ctx->iters; ++i)
    {
      ctx->set->set_bit (ctx->cpu);
      check (ctx->set->test_bit (ctx->cpu), "own bit visible after set");
      (void)ctx->set->snapshot ();
      ctx->set->clear_bit (ctx->cpu);
      check (!ctx->set->test_bit (ctx->cpu), "own bit cleared");
    }
  return nullptr;
}

void
test_atomic_cpu_set_concurrent ()
{
  if constexpr (MAX_CPUS < 4)
    {
      return;
    }

  atomic_cpu_set aset;
  constexpr size_t nthreads = 4;
  ktl::array<cpu_id_t, nthreads> targets = {
    0,
    1,
    static_cast<cpu_id_t> (MAX_CPUS > 64 ? 63 : MAX_CPUS - 2),
    static_cast<cpu_id_t> (MAX_CPUS - 1),
  };

  ktl::array<pthread_t, nthreads> tids{};
  ktl::array<atomic_stress_ctx, nthreads> ctxs{};
  for (size_t i = 0; i < nthreads; ++i)
    {
      ctxs[i] = { &aset, targets[i], 2000 };
      check (pthread_create (&tids[i], nullptr, atomic_stress_worker, &ctxs[i])
                 == 0,
             "pthread_create atomic_stress_worker");
    }
  for (size_t i = 0; i < nthreads; ++i)
    {
      pthread_join (tids[i], nullptr);
    }
  check (aset.is_empty (), "atomic_cpu_set empty after stress");
}

// Mutual IPI ping-pong test verifying Zone 1 ipi_pending + arch_pause dispatch
// and zero remote access to Zone 2 under TSan.
constexpr int IPI_ROUNDS = 200;
ktl::array<ktl::atomic<int>, 2> g_ipi_rx_count{};
ktl::atomic<bool> g_ap_ready{ false };

void
test_ipi_handler (cpu_local *self, ipi_reason reason)
{
  check (in_hard_irq (), "IPI handler runs in hard IRQ context");
  check (cur_cpu () == self, "cur_cpu matches self in IPI");
  if (reason == ipi_reason::TLB_SHOOTDOWN)
    {
      g_ipi_rx_count[self->cpu_id].fetch_add (1, ktl::memory_order_acq_rel);
    }
}

struct ap_worker_ctx
{
  cpu_local *cpu;
  uint32_t expected_id;
};

void *
ap_worker_main (void *arg)
{
  auto *ctx = static_cast<ap_worker_ctx *> (arg);
  arch_set_cur_cpu (ctx->cpu);

  // Acquire REGISTERED state published by BSP's cpu_register_ap ().
  check (ctx->cpu->state.load (ktl::memory_order_acquire)
             == cpu_state::REGISTERED,
         "AP observed REGISTERED");
  check (ctx->cpu->idle_task->id == ctx->expected_id,
         "AP observed published idle_task");
  check (ctx->cpu->rq->id == ctx->expected_id, "AP observed published rq");
  check (cur_cpu () == ctx->cpu, "AP cur_cpu with IRQs disabled");
  check (!in_hard_irq (), "AP not in hard IRQ initially");

  ctx->cpu->note_quiescent_state ();
  check (ctx->cpu->qs_count.load (ktl::memory_order_relaxed) == 1,
         "qs_count incremented");

  host_enable_irqs ();
  g_ap_ready.store (true, ktl::memory_order_release);

  // Send IPIs to BSP while simultaneously servicing IPIs from BSP via
  // arch_pause () (simulates mutual TLB shootdown wait without deadlock).
  for (int i = 0; i < IPI_ROUNDS; ++i)
    {
      arch_send_ipi (cpu_set::single (0), ipi_reason::TLB_SHOOTDOWN);
      arch_pause ();
    }
  while (g_ipi_rx_count[1].load (ktl::memory_order_acquire) == 0)
    {
      arch_pause ();
    }
  return nullptr;
}

void
test_lifecycle_and_mutual_ipi ()
{
  task_struct idle0{ 100 };
  runqueue rq0{ 100 };
  tlb_shootdown_slot tlb0{ 100 };
  timer_queue tq0{ 100 };
  cpu_asid_state asid0{ 100 };
  per_cpu_slab_cache slab0{ 100 };

  cpu_init_boot ();
  check (cpu_count () == 1, "cpu_count == 1 after cpu_init_boot");
  check (cur_cpu () == cpu_by_id (0), "BSP cur_cpu == cpu 0");
  check (cur_cpu_id_unsafe () == 0, "BSP cpu_id == 0");

  cpu_publish_registered (cpu_by_id (0),
                          { &idle0, &rq0, &tlb0, &tq0, &asid0, &slab0 });
  check (cpu_by_id (0)->state.load (ktl::memory_order_acquire)
             == cpu_state::REGISTERED,
         "BSP state REGISTERED");

  // Exercise hard-IRQ nesting predicate on BSP.
  host_enter_hard_irq ();
  check (in_hard_irq (), "in_hard_irq true inside IRQ");
  host_exit_hard_irq ();
  check (!in_hard_irq (), "in_hard_irq false after IRQ");

  if constexpr (MAX_CPUS < 2)
    {
      return;
    }

  task_struct idle1{ 200 };
  runqueue rq1{ 200 };
  tlb_shootdown_slot tlb1{ 200 };
  timer_queue tq1{ 200 };
  cpu_asid_state asid1{ 200 };
  per_cpu_slab_cache slab1{ 200 };

  cpu_local *ap
      = cpu_register_ap ({ &idle1, &rq1, &tlb1, &tq1, &asid1, &slab1 });
  check (ap == cpu_by_id (1) && cpu_count () == 2, "AP registered as cpu 1");

  host_set_ipi_handler (test_ipi_handler);
  host_enable_irqs ();

  ap_worker_ctx ctx{ ap, 200 };
  pthread_t ap_tid{};
  check (pthread_create (&ap_tid, nullptr, ap_worker_main, &ctx) == 0,
         "pthread_create ap_worker_main");

  while (!g_ap_ready.load (ktl::memory_order_acquire))
    {
      arch_pause ();
    }

  for (int i = 0; i < IPI_ROUNDS; ++i)
    {
      arch_send_ipi (cpu_set::single (1), ipi_reason::TLB_SHOOTDOWN);
      arch_pause ();
    }
  while (g_ipi_rx_count[0].load (ktl::memory_order_acquire) == 0)
    {
      arch_pause ();
    }

  pthread_join (ap_tid, nullptr);
  // Drain any trailing coalesced IPI.
  arch_pause ();
  check (g_ipi_rx_count[0].load (ktl::memory_order_acquire) >= 1,
         "BSP received IPIs from AP");
  check (g_ipi_rx_count[1].load (ktl::memory_order_acquire) >= 1,
         "AP received IPIs from BSP");
}

} // namespace

int
main ()
{
  test_bit_set_words ();
  test_cpu_set_basics ();
  test_atomic_cpu_set_concurrent ();
  test_lifecycle_and_mutual_ipi ();
  printf ("test_percpu (MAX_CPUS=%zu, CACHE_LINE_SIZE=%zu): ALL PASSED\n",
          MAX_CPUS, CACHE_LINE_SIZE);
  return 0;
}
