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
// Host programmable interrupt controller simulator and pthread-backed strong
// overrides for Lume's threaded-IRQ wait/wake/spawn/quiesce hooks.

#include "irq_host.h"
#include "arch_host.h"

#include <pthread.h>
#include <sched.h>

#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/task.h>

namespace
{

class pthread_mutex_guard
{
public:
  explicit pthread_mutex_guard (pthread_mutex_t *mu) noexcept : m_mu (mu)
  {
    pthread_mutex_lock (m_mu);
  }

  ~pthread_mutex_guard () noexcept { pthread_mutex_unlock (m_mu); }

  pthread_mutex_guard (const pthread_mutex_guard &) = delete;
  pthread_mutex_guard &operator= (const pthread_mutex_guard &) = delete;

private:
  pthread_mutex_t *m_mu;
};

struct host_irq_thread_slot
{
  pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
  pthread_t tid{};
  bool has_thread = false;
};

ktl::array<host_irq_thread_slot, MAX_IRQS> g_thread_slots{};
ktl::atomic<uint64_t> g_backoff_count{ 0 };
ktl::atomic<cpu_id_t> g_worker_cpu{ 0 };
ktl::atomic<lx_status_t> g_spawn_fail_status{ LX_OK };

void *
host_irq_thread_entry (void *arg)
{
  auto *desc = static_cast<irq_desc *> (arg);
  const cpu_id_t cid = g_worker_cpu.load (ktl::memory_order_acquire);
  arch_set_cur_cpu (cpu_by_id (cid));
  host_enable_irqs ();

  irq_thread_loop (desc);
  return nullptr;
}

} // namespace

// ---- host_pic virtual overrides ----

lx_status_t
host_pic::mask (uint32_t hwirq) noexcept
{
  if (hwirq >= irq_count ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  host_pic_line &ln = lines[hwirq];
  ln.mask_count.fetch_add (1, ktl::memory_order_relaxed);
  if (ln.fail_mask.load (ktl::memory_order_acquire))
    {
      return LX_ERR_IO;
    }
  ln.masked.store (true, ktl::memory_order_release);
  return LX_OK;
}

lx_status_t
host_pic::unmask (uint32_t hwirq) noexcept
{
  if (hwirq >= irq_count ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  host_pic_line &ln = lines[hwirq];
  if (ln.fail_unmask.load (ktl::memory_order_acquire))
    {
      return LX_ERR_IO;
    }
  ln.masked.store (false, ktl::memory_order_release);
  ln.unmask_count.fetch_add (1, ktl::memory_order_relaxed);
  return LX_OK;
}

void
host_pic::eoi (uint32_t hwirq) noexcept
{
  if (hwirq < irq_count ())
    {
      lines[hwirq].eoi_count.fetch_add (1, ktl::memory_order_relaxed);
    }
}

lx_status_t
host_pic::disable_line (uint32_t hwirq) noexcept
{
  if (hwirq >= irq_count ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  host_pic_line &ln = lines[hwirq];
  ln.masked.store (true, ktl::memory_order_release);
  ln.enabled.store (false, ktl::memory_order_release);
  ln.disable_count.fetch_add (1, ktl::memory_order_relaxed);
  return LX_OK;
}

lx_status_t
host_pic::enable_line (uint32_t hwirq) noexcept
{
  if (hwirq >= irq_count ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  host_pic_line &ln = lines[hwirq];
  if (ln.fail_enable.load (ktl::memory_order_acquire))
    {
      return LX_ERR_IO;
    }
  const lx_status_t st = unmask (hwirq);
  if (st != LX_OK)
    {
      return st;
    }
  ln.enabled.store (true, ktl::memory_order_release);
  ln.enable_count.fetch_add (1, ktl::memory_order_relaxed);
  return LX_OK;
}

lx_status_t
host_pic::configure (uint32_t hwirq, irq_trigger_mode mode,
                     irq_polarity pol) noexcept
{
  if (hwirq >= irq_count ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  lines[hwirq].trigger.store (static_cast<uint8_t> (mode),
                              ktl::memory_order_release);
  lines[hwirq].polarity.store (static_cast<uint8_t> (pol),
                               ktl::memory_order_release);
  return LX_OK;
}

lx_status_t
host_pic::set_affinity (uint32_t hwirq, const cpu_set &targets) noexcept
{
  if (hwirq >= irq_count () || targets.empty ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  lines[hwirq].affinity = targets;
  return LX_OK;
}

void
host_pic::init_cpu () noexcept
{
  init_cpu_count.fetch_add (1, ktl::memory_order_release);
}

void
host_pic::shutdown_cpu () noexcept
{
  shutdown_cpu_count.fetch_add (1, ktl::memory_order_release);
}

lx_status_t
host_pic::suspend_cpu () noexcept
{
  suspend_cpu_count.fetch_add (1, ktl::memory_order_release);
  return LX_OK;
}

lx_status_t
host_pic::resume_cpu () noexcept
{
  resume_cpu_count.fetch_add (1, ktl::memory_order_release);
  return LX_OK;
}

bool
host_pic::msi_is_supported () const noexcept
{
  return msi_enabled.load (ktl::memory_order_acquire);
}

lx::result<irq_msi_block>
host_pic::msi_alloc_block (uint32_t count, bool is_msix) noexcept
{
  if (!msi_is_supported () || count == 0 || count > irq_count ())
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }
  for (uint32_t i = 0; i + count <= irq_count (); ++i)
    {
      bool ok = true;
      for (uint32_t j = 0; j < count; ++j)
        {
          if (msi_used[i + j])
            {
              ok = false;
              break;
            }
        }
      if (!ok)
        {
          continue;
        }
      for (uint32_t j = 0; j < count; ++j)
        {
          msi_used[i + j] = true;
        }
      irq_msi_block block{};
      block.target_addr = 0xfee00000u;
      block.target_data = 0x40u + i;
      block.base_irq = base_irq () + i;
      block.num_irqs = count;
      block.is_msix = is_msix;
      block.allocated = true;
      return lx::ok (block);
    }
  return lx::error (LX_ERR_NO_RESOURCES);
}

void
host_pic::msi_free_block (irq_msi_block *block) noexcept
{
  if (block == nullptr || !block->allocated || block->base_irq < base_irq ())
    {
      return;
    }
  const uint32_t off = block->base_irq - base_irq ();
  if (off + block->num_irqs > irq_count ())
    {
      return;
    }
  for (uint32_t j = 0; j < block->num_irqs; ++j)
    {
      msi_used[off + j] = false;
    }
  block->allocated = false;
}

lx_status_t
host_pic::msi_mask_unmask (const irq_msi_block *block, uint32_t msi_id,
                           bool do_mask) noexcept
{
  if (block == nullptr || !block->allocated || msi_id >= block->num_irqs
      || block->base_irq < base_irq ())
    {
      return LX_ERR_INVALID_ARGS;
    }
  const uint32_t hwirq = (block->base_irq - base_irq ()) + msi_id;
  return do_mask ? mask (hwirq) : unmask (hwirq);
}

lx_status_t
host_pic::init (ktl::string_view name, uint32_t base_irq,
                uint32_t num_lines) noexcept
{
  if (num_lines == 0 || num_lines > HOST_PIC_MAX_LINES)
    {
      return LX_ERR_INVALID_ARGS;
    }

  init_cpu_count.store (0, ktl::memory_order_release);
  shutdown_cpu_count.store (0, ktl::memory_order_release);
  suspend_cpu_count.store (0, ktl::memory_order_release);
  resume_cpu_count.store (0, ktl::memory_order_release);
  for (uint32_t i = 0; i < num_lines; ++i)
    {
      msi_used[i] = false;
      lines[i].masked.store (true, ktl::memory_order_release);
      lines[i].enabled.store (false, ktl::memory_order_release);
      lines[i].fail_mask.store (false, ktl::memory_order_release);
      lines[i].fail_unmask.store (false, ktl::memory_order_release);
      lines[i].fail_enable.store (false, ktl::memory_order_release);
      lines[i].mask_count.store (0, ktl::memory_order_release);
      lines[i].unmask_count.store (0, ktl::memory_order_release);
      lines[i].eoi_count.store (0, ktl::memory_order_release);
      lines[i].disable_count.store (0, ktl::memory_order_release);
      lines[i].enable_count.store (0, ktl::memory_order_release);
      lines[i].affinity = cpu_set::single (0);
    }

  set_domain (name, base_irq, num_lines);
  return irq_register_controller (this);
}

void
host_pic::teardown () noexcept
{
  irq_unregister_controller (this);
}

// ---- Strong overrides of kernel/irq.cc threaded-IRQ hooks ----

void
irq_wake_thread (irq_desc *desc) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS);
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  const pthread_mutex_guard guard (&slot.mu);
  pthread_cond_broadcast (&slot.cv);
}

void
irq_wait_pending (irq_desc *desc) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS);
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  const pthread_mutex_guard guard (&slot.mu);
  while (!desc->has_any_state (irq_state_bits::PENDING
                               | irq_state_bits::STOPPING))
    {
      pthread_cond_wait (&slot.cv, &slot.mu);
    }
}

void
irq_backoff_sleep (uint32_t) noexcept
{
  g_backoff_count.fetch_add (1, ktl::memory_order_release);
  sched_yield ();
}

lx_status_t
irq_spawn_thread (irq_desc *desc) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS);
  const lx_status_t injected
      = g_spawn_fail_status.load (ktl::memory_order_acquire);
  if (injected != LX_OK)
    {
      return injected;
    }
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  const pthread_mutex_guard guard (&slot.mu);
  LX_ASSERT (!slot.has_thread);
  const int rc
      = pthread_create (&slot.tid, nullptr, host_irq_thread_entry, desc);
  if (rc != 0)
    {
      return LX_ERR_NO_MEMORY;
    }
  slot.has_thread = true;
  return LX_OK;
}

void
irq_notify_thread_exit (irq_desc *desc) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS);
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  const pthread_mutex_guard guard (&slot.mu);
  pthread_cond_broadcast (&slot.cv);
}

void
irq_wait_thread_exit (irq_desc *desc) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS);
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  pthread_t tid{};
  bool join_needed = false;

  {
    const pthread_mutex_guard guard (&slot.mu);
    while (desc->thread_alive.load (ktl::memory_order_acquire))
      {
        pthread_cond_wait (&slot.cv, &slot.mu);
      }
    if (slot.has_thread)
      {
        tid = slot.tid;
        slot.has_thread = false;
        join_needed = true;
      }
  }

  if (join_needed)
    {
      pthread_join (tid, nullptr);
    }
}

void
irq_notify_action_quiesced (irq_desc *desc) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS);
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  const pthread_mutex_guard guard (&slot.mu);
  pthread_cond_broadcast (&slot.cv);
}

void
irq_wait_action_quiesced (irq_desc *desc, const irq_action *action) noexcept
{
  LX_ASSERT (desc != nullptr && desc->irq < MAX_IRQS && action != nullptr);
  host_irq_thread_slot &slot = g_thread_slots[desc->irq];
  const pthread_mutex_guard guard (&slot.mu);
  while (action->active_calls.load (ktl::memory_order_acquire) != 0)
    {
      pthread_cond_wait (&slot.cv, &slot.mu);
    }
}

// ---- Host PIC simulator helpers ----

lx_status_t
host_pic_init (host_pic *pic, ktl::string_view name, uint32_t base_irq,
               uint32_t num_lines) noexcept
{
  if (pic == nullptr)
    {
      return LX_ERR_INVALID_ARGS;
    }
  return pic->init (name, base_irq, num_lines);
}

void
host_pic_teardown (host_pic *pic) noexcept
{
  if (pic != nullptr)
    {
      pic->teardown ();
    }
}

void
host_irq_inject_on_current_cpu (host_pic *pic, uint32_t hwirq) noexcept
{
  LX_ASSERT (pic != nullptr);
  const arch_irq_state_t st = arch_irq_save ();
  const bool prev_enabled = (st == 0);
  irq_enter ();
  irq_dispatch_hwirq (pic, hwirq);
  irq_exit (prev_enabled);
  arch_irq_restore (st);
}

uint64_t
host_irq_backoff_count () noexcept
{
  return g_backoff_count.load (ktl::memory_order_acquire);
}

void
host_irq_reset_backoff_count () noexcept
{
  g_backoff_count.store (0, ktl::memory_order_release);
}

void
host_irq_set_worker_cpu (cpu_id_t cid) noexcept
{
  g_worker_cpu.store (cid, ktl::memory_order_release);
}

void
host_irq_set_spawn_fail (lx_status_t st) noexcept
{
  g_spawn_fail_status.store (st, ktl::memory_order_release);
}
