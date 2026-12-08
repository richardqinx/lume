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
// Unified scheduling and synchronization entity (task_struct).

#ifndef LUME_TASK_H
#define LUME_TASK_H

#include <stddef.h>
#include <stdint.h>

#include <arch/context.h>
#include <kbl/intrusive_double_list.h>
#include <kbl/ref_counted.h>
#include <ktl/atomic.h>
#include <lume/assert.h>
#include <lume/context.h>
#include <lume/cpu_local.h>
#include <lume/cpu_set.h>
#include <lume/spin_lock.h>
#include <lume/thread_annotations.h>

using tid_t = uint64_t;
using pid_t = int32_t;

class wait_queue;
struct turnstile;

enum class task_kind : uint8_t
{
  USER = 0,
  KERNEL = 1,
  IRQ = 2,
  IDLE = 3,
};

enum class task_state : uint8_t
{
  NEW = 0,
  READY = 1,
  RUNNING = 2,
  BLOCKED = 3,
  ZOMBIE = 4,
  DEAD = 5,
};

enum class ts_wake_status : uint8_t
{
  NONE = 0,
  HANDOFF_ACQUIRED = 1,
  RETRY = 2,
};

// Unified kernel task descriptor (64-byte aligned so 8-byte mutex/rwlock
// states can encode low-4-bit status flags alongside owner pointers).
struct alignas (CACHE_LINE_SIZE) task_struct
    : public kbl::ref_counted<task_struct>
{
  // ---- Identity ----
  tid_t tid = 0;
  pid_t tgid = 0;
  task_kind kind = task_kind::KERNEL;

  // ---- Execution & Scheduling State ----
  task_state state = task_state::NEW;
  uint32_t preempt_count = 0;

  // Atomic CPU index where this task is currently running (or CPU_ID_INVALID).
  ktl::atomic<cpu_id_t> curr_cpu{ CPU_ID_INVALID };

  // Atomic CPU index of the runqueue currently holding this READY task.
  ktl::atomic<cpu_id_t> rq_cpu{ CPU_ID_INVALID };

  cpu_set affinity{};

  // Runqueue priority key and remaining timeslice (owned by rq->lock, 5c).
  int32_t rq_prio = 0;
  uint32_t slice_remaining = 0;

  // ---- Priority Inheritance & Turnstile State ----
  // Level 5b2 leaf lock: acquired after turnstile_bucket (5b1), before rq (5c).
  irq_spin_lock pi_lock;

  int32_t base_prio = 0;
  int32_t effective_prio TA_GUARDED (pi_lock) = 0;

  // Intrusive queue hook: belongs to at most one runqueue, wait_queue, or
  // turnstile at any moment.
  kbl::doubly_linked_list_node_state<task_struct *> sched_node;

  wait_queue *blocked_wq = nullptr;
  turnstile *blocked_ts TA_GUARDED (pi_lock) = nullptr;
  turnstile *spare_ts TA_GUARDED (pi_lock) = nullptr;
  turnstile *held_turnstiles TA_GUARDED (pi_lock) = nullptr;
  ts_wake_status wake_status TA_GUARDED (pi_lock) = ts_wake_status::NONE;

  // ---- Architecture & Kernel Stack ----
  arch_context arch_ctx{};
  void *kernel_stack_base = nullptr;
  size_t kernel_stack_size = 0;
};

static_assert (alignof (task_struct) >= CACHE_LINE_SIZE
               && alignof (task_struct) >= 16);

// Heuristic check for adaptive spinning only (called with preemption disabled;
// Type-Stable + synchronize_preempt () guarantees owner memory stays valid).
[[nodiscard]] inline bool
task_is_running_on_cpu (const task_struct *owner) noexcept
{
  LX_DEBUG_ASSERT (!is_preemptible ());
  if (owner == nullptr)
    {
      return false;
    }
  const cpu_id_t cid = owner->curr_cpu.load (ktl::memory_order_acquire);
  if (cid == CPU_ID_INVALID)
    {
      return false;
    }
  return cpu_by_id (cid)->current_task.load (ktl::memory_order_acquire)
         == owner;
}

#endif // LUME_TASK_H
