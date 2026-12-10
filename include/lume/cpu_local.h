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
// Layer 1 static Per-CPU descriptor (dual cache-line isolated) and lifecycle.

#ifndef LUME_CPU_LOCAL_H
#define LUME_CPU_LOCAL_H

#include <stddef.h>
#include <stdint.h>

#include <kbl/enum_bits.h>
#include <ktl/atomic.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/cpu_set.h>
#include <lume/result.h>

struct task_struct;
struct runqueue;
struct tlb_shootdown_slot;
struct timer_queue;
struct cpu_asid_state;
struct per_cpu_slab_cache;

// Monotonic per-CPU lifecycle state (single source of truth).
enum class cpu_state : uint8_t
{
  ABSENT = 0,
  REGISTERED = 1,
  ONLINE = 2,
  OFFLINE = 3,
};

enum class resched_bits : uint32_t
{
  NONE = 0,
  PREEMPT = 1u << 0,
  TICK = 1u << 1,
  IPI = 1u << 2,
};
KBL_ENABLE_ENUM_BITS (resched_bits)

// Subsystem pointers installed atomically on the ABSENT -> REGISTERED edge.
struct cpu_subsystems
{
  task_struct *idle_task = nullptr;
  runqueue *rq = nullptr;
  tlb_shootdown_slot *tlb_slot = nullptr;
  timer_queue *timer_q = nullptr;
  cpu_asid_state *asid_state = nullptr;
  per_cpu_slab_cache *slab_cache = nullptr;
};

// Dual cache-line isolated Per-CPU descriptor:
// - Zone 1 (Line 0): cross-CPU hot and read-mostly published metadata.
// - Zone 2 (Line 1): strictly CPU-private hot state (zero remote access).
struct alignas (CACHE_LINE_SIZE) cpu_local
{
  // ---- Zone 1: Cross-CPU Hot & Read-Mostly Published Metadata (Line 0) ----

  cpu_id_t cpu_id = CPU_ID_INVALID;
  ktl::atomic<cpu_state> state{ cpu_state::ABSENT };
  uint8_t numa_domain_id = 0;
  ktl::atomic<uint32_t> resched_flags{ 0 };
  ktl::atomic<uint32_t> ipi_pending{ 0 };
  ktl::atomic<task_struct *> current_task{ nullptr };
  ktl::atomic<uint64_t> qs_count{ 0 };
  task_struct *idle_task = nullptr;
  runqueue *rq = nullptr;
  tlb_shootdown_slot *tlb_slot = nullptr;
  timer_queue *timer_q = nullptr;

  // ---- Zone 2: Strictly CPU-Private Hot State (Line 1) ----

  alignas (CACHE_LINE_SIZE) uint32_t irq_depth = 0;
  cpu_asid_state *asid_state = nullptr;
  per_cpu_slab_cache *slab_cache = nullptr;
  arch_cpu_state arch{};

  [[nodiscard]] bool
  is_online (ktl::memory_order order
             = ktl::memory_order_acquire) const noexcept
  {
    return state.load (order) == cpu_state::ONLINE;
  }

  // Local quiescent-state tick; caller must have local IRQs disabled.
  void
  note_quiescent_state () noexcept
  {
    LX_DEBUG_ASSERT (arch_irqs_disabled ());
    const uint64_t next = qs_count.load (ktl::memory_order_relaxed) + 1;
    qs_count.store (next, ktl::memory_order_release);
  }
};

static_assert (alignof (cpu_local) == CACHE_LINE_SIZE);
static_assert (sizeof (arch_cpu_state) <= 40);
static_assert (offsetof (cpu_local, irq_depth) == CACHE_LINE_SIZE,
               "Zone 1 must fit in Cache Line 0 without spilling into Zone 2");
static_assert (sizeof (cpu_local) == 2 * CACHE_LINE_SIZE,
               "cpu_local must stay compact within exactly 2 cache lines");

// Include architecture inline operations after cpu_local is complete so
// assembly helpers can reference offsetof (cpu_local, ...) directly.
#include <arch/cpu_ops.h>

// Internal debug hook overridden once task_struct/preempt_count is linked.
[[nodiscard]] bool cur_cpu_preempt_disabled_debug () noexcept;

// Safe local-CPU accessor: requires PREEMPT_DISABLED, HARD_IRQ, or early boot.
[[nodiscard]] inline cpu_local *
cur_cpu () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled () || arch_cur_irq_depth () > 0
                   || cur_cpu_preempt_disabled_debug ());
  return arch_cur_cpu ();
}

// Migration-safe interrupt-context predicate (safe in all contexts).
[[nodiscard]] inline bool
in_hard_irq () noexcept
{
  return arch_cur_irq_depth () != 0;
}

// Diagnostic / logging only: value may become stale in preemptible THREAD.
[[nodiscard]] inline cpu_id_t
cur_cpu_id_unsafe () noexcept
{
  return arch_cur_cpu_id_raw ();
}

// Global read-only query and traversal helpers.
[[nodiscard]] uint32_t cpu_count () noexcept;
[[nodiscard]] cpu_local *cpu_by_id (cpu_id_t id) noexcept;
[[nodiscard]] cpu_set
cpu_online_snapshot (ktl::memory_order order
                     = ktl::memory_order_acquire) noexcept;

template <typename Fn>
void
for_each_online_cpu (Fn fn, ktl::memory_order order
                            = ktl::memory_order_acquire) noexcept
{
  const cpu_set online = cpu_online_snapshot (order);
  online.for_each ([&fn] (cpu_id_t id) noexcept { fn (cpu_by_id (id)); });
}

// Per-CPU lifecycle management.
void cpu_init_boot () noexcept;
void cpu_publish_registered (cpu_local *cpu,
                             const cpu_subsystems &subs) noexcept;
[[nodiscard]] cpu_local *cpu_register_ap (const cpu_subsystems &subs) noexcept;
void cpu_mark_online () noexcept;
[[nodiscard]] lx::result<void> cpu_go_offline () noexcept;

#endif // LUME_CPU_LOCAL_H
