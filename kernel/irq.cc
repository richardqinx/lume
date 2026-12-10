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
// Machine-independent IRQ lifecycle, multi-domain controller registry, shared
// IRQ descriptors, and v9 threaded IRQ state machine with storm protection.

#include <lume/irq.h>

#include <ktl/array.h>
#include <lume/assert.h>
#include <lume/compiler.h>
#include <lume/context.h>

namespace
{

// Static zero-heap descriptor & controller tables (constinit BSS storage via
// kbl::lazy_init<..., DISABLED>).
alignas (
    CACHE_LINE_SIZE) constinit ktl::array<irq_desc, MAX_IRQS> g_irq_descs{};

constinit irq_spin_lock g_ctrl_registry_lock{};
constinit ktl::array<irq_controller *, MAX_IRQ_CONTROLLERS> g_controllers{};

// Invokes every non-removed action on `desc` without holding ctrl_lock across
// callbacks.  Returns true iff at least one action returned HANDLED.
[[nodiscard]] bool
invoke_actions_unlocked (irq_desc *desc) noexcept
{
  bool any_handled = false;
  bool need_notify = false;

  arch_irq_state_t irq_state = desc->ctrl_lock.acquire ();
  if (desc->controller == nullptr)
    {
      desc->ctrl_lock.release (irq_state);
      return false;
    }

  auto &list = desc->actions.get ();
  auto it = list.begin ();
  while (it != list.end ())
    {
      irq_action *act = &(*it);
      if (act->removed)
        {
          ++it;
          continue;
        }

      // Pin action so concurrent irq_unregister () cannot unlink or destroy
      // it while ctrl_lock is released during handler invocation.
      act->active_calls.fetch_add (1, ktl::memory_order_acq_rel);
      const uint32_t irq_num = desc->irq;
      desc->ctrl_lock.release (irq_state);

      if (act->handler (irq_num) == irq_return::HANDLED)
        {
          any_handled = true;
        }

      irq_state = desc->ctrl_lock.acquire ();
      auto next_it = it;
      ++next_it;
      const uint32_t prev
          = act->active_calls.fetch_sub (1, ktl::memory_order_acq_rel);
      if (prev == 1 && act->removed)
        {
          need_notify = true;
        }
      it = next_it;
    }
  desc->ctrl_lock.release (irq_state);

  if (need_notify)
    {
      irq_notify_action_quiesced (desc);
    }

  return any_handled;
}

// Polls all non-removed actions' device_irq_asserted () callbacks without
// holding ctrl_lock.  Returns true iff any shared device still asserts IRQ.
[[nodiscard]] bool
any_device_irq_asserted_unlocked (irq_desc *desc) noexcept
{
  bool asserted = false;
  bool need_notify = false;

  arch_irq_state_t irq_state = desc->ctrl_lock.acquire ();
  if (desc->controller == nullptr)
    {
      desc->ctrl_lock.release (irq_state);
      return false;
    }

  auto &list = desc->actions.get ();
  auto it = list.begin ();
  while (it != list.end ())
    {
      irq_action *act = &(*it);
      if (act->removed || !act->device_irq_asserted)
        {
          ++it;
          continue;
        }

      act->active_calls.fetch_add (1, ktl::memory_order_acq_rel);
      desc->ctrl_lock.release (irq_state);

      if (act->device_irq_asserted ())
        {
          asserted = true;
        }

      irq_state = desc->ctrl_lock.acquire ();
      auto next_it = it;
      ++next_it;
      const uint32_t prev
          = act->active_calls.fetch_sub (1, ktl::memory_order_acq_rel);
      if (prev == 1 && act->removed)
        {
          need_notify = true;
        }
      it = next_it;

      if (asserted)
        {
          break;
        }
    }
  desc->ctrl_lock.release (irq_state);

  if (need_notify)
    {
      irq_notify_action_quiesced (desc);
    }

  return asserted;
}

} // namespace

// ---- Reserved weak contract hooks ----

LX_WEAK void
sched_preempt_from_irq () noexcept
{
}

LX_WEAK void
irq_wake_thread (irq_desc *) noexcept
{
}

LX_WEAK void
irq_wait_pending (irq_desc *desc) noexcept
{
  while (!desc->has_any_state (irq_state_bits::PENDING
                               | irq_state_bits::STOPPING))
    {
      arch_pause ();
    }
}

LX_WEAK void
irq_backoff_sleep (uint32_t) noexcept
{
  arch_pause ();
}

LX_WEAK lx_status_t
irq_spawn_thread (irq_desc *) noexcept
{
  return LX_ERR_NOT_SUPPORTED;
}

LX_WEAK void
irq_notify_thread_exit (irq_desc *) noexcept
{
}

LX_WEAK void
irq_wait_thread_exit (irq_desc *desc) noexcept
{
  while (desc->thread_alive.load (ktl::memory_order_acquire))
    {
      arch_pause ();
    }
}

LX_WEAK void
irq_notify_action_quiesced (irq_desc *) noexcept
{
}

LX_WEAK void
irq_wait_action_quiesced (irq_desc *, const irq_action *action) noexcept
{
  while (action->active_calls.load (ktl::memory_order_acquire) != 0)
    {
      arch_pause ();
    }
}

LX_WEAK lx_status_t
vm_handle_page_fault (uintptr_t, vm_pf_flags, bool, arch_trap_frame *) noexcept
{
  return LX_ERR_NOT_SUPPORTED;
}

LX_WEAK void
arch_syscall_dispatch (arch_trap_frame *) noexcept
{
  LX_PANIC ("arch_syscall_dispatch called before syscall layer linked");
}

LX_WEAK lx_status_t
arch_user_exception_dispatch (uint32_t, uintptr_t, arch_trap_frame *) noexcept
{
  return LX_ERR_NOT_SUPPORTED;
}

LX_WEAK ktl::optional<uintptr_t>
arch_kernel_fixup_lookup (uintptr_t) noexcept
{
  return ktl::nullopt;
}

// ---- Hard-IRQ lifecycle ----

void
irq_enter () noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  cpu_local *self = cur_cpu ();
  self->irq_depth++;
  LX_BARRIER ();
}

void
irq_exit (bool prev_irqs_enabled) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  cpu_local *self = cur_cpu ();
  LX_DEBUG_ASSERT (self->irq_depth > 0);
  LX_BARRIER ();
  self->irq_depth--;

  if (self->irq_depth == 0 && prev_irqs_enabled && preempt_count () == 0
      && self->resched_flags.load (ktl::memory_order_acquire) != 0)
    {
      sched_preempt_from_irq ();
    }
}

// ---- Multi-domain interrupt controller registry ----

lx_status_t
irq_register_controller (irq_controller *ctrl) noexcept
{
  if (ctrl == nullptr || ctrl->irq_count () == 0
      || ctrl->base_irq () >= MAX_IRQS
      || ctrl->irq_count () > MAX_IRQS - ctrl->base_irq ())
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_spin_lock_guard reg_guard (&g_ctrl_registry_lock);

  const uint32_t new_end = ctrl->base_irq () + ctrl->irq_count ();
  size_t free_slot = MAX_IRQ_CONTROLLERS;
  for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
    {
      irq_controller *existing = g_controllers[i];
      if (existing == nullptr)
        {
          if (free_slot == MAX_IRQ_CONTROLLERS)
            {
              free_slot = i;
            }
          continue;
        }
      const uint32_t ex_end = existing->base_irq () + existing->irq_count ();
      if (ctrl->base_irq () < ex_end && existing->base_irq () < new_end)
        {
          return LX_ERR_ALREADY_EXISTS;
        }
    }

  if (free_slot == MAX_IRQ_CONTROLLERS)
    {
      return LX_ERR_NO_RESOURCES;
    }

  for (uint32_t i = 0; i < ctrl->irq_count (); ++i)
    {
      const uint32_t global_irq = ctrl->base_irq () + i;
      irq_desc *desc = &g_irq_descs[global_irq];
      desc->ctrl_lock.acquire_irqs_disabled ();
      desc->actions.initialize ();
      desc->controller = ctrl;
      desc->irq = global_irq;
      desc->hwirq = i;
      desc->trigger = irq_trigger_mode::EDGE;
      desc->polarity = irq_polarity::HIGH;
      desc->mode = irq_mode::THREADED;
      desc->consecutive_unhandled = 0;
      desc->stats = {};
      desc->affinity = cpu_set::single (0);
      desc->store_state (irq_state_bits::DISABLED);
      desc->thread_alive.store (false, ktl::memory_order_release);
      desc->ctrl_lock.release_keep_irqs_disabled ();
    }

  g_controllers[free_slot] = ctrl;
  return LX_OK;
}

void
irq_unregister_controller (irq_controller *ctrl) noexcept
{
  LX_ASSERT (ctrl != nullptr);

  irq_spin_lock_guard reg_guard (&g_ctrl_registry_lock);

  for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
    {
      if (g_controllers[i] == ctrl)
        {
          g_controllers[i] = nullptr;
          for (uint32_t off = 0; off < ctrl->irq_count (); ++off)
            {
              irq_desc *desc = &g_irq_descs[ctrl->base_irq () + off];
              desc->ctrl_lock.acquire_irqs_disabled ();
              LX_ASSERT (desc->actions.get ().is_empty ());
              LX_ASSERT (!desc->thread_alive.load (ktl::memory_order_acquire));
              desc->actions.get ().~irq_action_list ();
              desc->controller = nullptr;
              desc->store_state (irq_state_bits::DISABLED);
              desc->ctrl_lock.release_keep_irqs_disabled ();
            }
          return;
        }
    }
}

irq_controller *
irq_lookup_controller (uint32_t irq) noexcept
{
  if (irq >= MAX_IRQS)
    {
      return nullptr;
    }
  return g_irq_descs[irq].controller;
}

void
irq_init_controllers_percpu () noexcept
{
  ktl::array<irq_controller *, MAX_IRQ_CONTROLLERS> snapshot{};
  size_t count = 0;
  {
    irq_spin_lock_guard guard (&g_ctrl_registry_lock);
    for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
      {
        if (g_controllers[i] != nullptr)
          {
            snapshot[count++] = g_controllers[i];
          }
      }
  }
  for (size_t i = 0; i < count; ++i)
    {
      snapshot[i]->init_cpu ();
    }
}

void
irq_shutdown_controllers_percpu () noexcept
{
  ktl::array<irq_controller *, MAX_IRQ_CONTROLLERS> snapshot{};
  size_t count = 0;
  {
    irq_spin_lock_guard guard (&g_ctrl_registry_lock);
    for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
      {
        if (g_controllers[i] != nullptr)
          {
            snapshot[count++] = g_controllers[i];
          }
      }
  }
  for (size_t i = 0; i < count; ++i)
    {
      snapshot[i]->shutdown_cpu ();
    }
}

lx_status_t
irq_suspend_controllers_percpu () noexcept
{
  ktl::array<irq_controller *, MAX_IRQ_CONTROLLERS> snapshot{};
  size_t count = 0;
  {
    irq_spin_lock_guard guard (&g_ctrl_registry_lock);
    for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
      {
        if (g_controllers[i] != nullptr)
          {
            snapshot[count++] = g_controllers[i];
          }
      }
  }
  for (size_t i = 0; i < count; ++i)
    {
      const lx_status_t st = snapshot[i]->suspend_cpu ();
      if (st != LX_OK)
        {
          return st;
        }
    }
  return LX_OK;
}

lx_status_t
irq_resume_controllers_percpu () noexcept
{
  ktl::array<irq_controller *, MAX_IRQ_CONTROLLERS> snapshot{};
  size_t count = 0;
  {
    irq_spin_lock_guard guard (&g_ctrl_registry_lock);
    for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
      {
        if (g_controllers[i] != nullptr)
          {
            snapshot[count++] = g_controllers[i];
          }
      }
  }
  for (size_t i = 0; i < count; ++i)
    {
      const lx_status_t st = snapshot[i]->resume_cpu ();
      if (st != LX_OK)
        {
          return st;
        }
    }
  return LX_OK;
}

// ---- Descriptor configuration, registration, and synchronization ----

irq_desc *
irq_get_desc (uint32_t irq) noexcept
{
  if (irq >= MAX_IRQS)
    {
      return nullptr;
    }
  return &g_irq_descs[irq];
}

lx_status_t
irq_configure (uint32_t irq, irq_trigger_mode mode,
               irq_polarity polarity) noexcept
{
  if (irq >= MAX_IRQS)
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_desc *desc = &g_irq_descs[irq];
  irq_spin_lock_guard guard (&desc->ctrl_lock);
  if (desc->controller == nullptr)
    {
      return LX_ERR_NOT_FOUND;
    }

  const lx_status_t st
      = desc->controller->configure (desc->hwirq, mode, polarity);
  if (st != LX_OK)
    {
      return st;
    }

  desc->trigger = mode;
  desc->polarity = polarity;
  return LX_OK;
}

lx_status_t
irq_set_affinity (uint32_t irq, const cpu_set &targets) noexcept
{
  if (irq >= MAX_IRQS || targets.empty ())
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_desc *desc = &g_irq_descs[irq];
  irq_spin_lock_guard guard (&desc->ctrl_lock);
  if (desc->controller == nullptr)
    {
      return LX_ERR_NOT_FOUND;
    }
  const lx_status_t st = desc->controller->set_affinity (desc->hwirq, targets);
  if (st == LX_OK)
    {
      desc->affinity = targets;
    }
  return st;
}

lx_status_t
irq_register (uint32_t irq, irq_action *action, irq_mode mode) noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());

  if (irq >= MAX_IRQS || action == nullptr || !action->handler
      || action->in_container ())
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_desc *desc = &g_irq_descs[irq];
  bool is_first = false;

  {
    irq_spin_lock_guard guard (&desc->ctrl_lock);
    if (desc->controller == nullptr)
      {
        return LX_ERR_NOT_FOUND;
      }

    auto &list = desc->actions.get ();

    // Check existing active actions for shared-line compatibility.
    bool has_active = false;
    for (const irq_action &existing : list)
      {
        if (existing.removed)
          {
            continue;
          }
        has_active = true;
        if (!existing.shared || !action->shared || desc->mode != mode)
          {
            return LX_ERR_ALREADY_EXISTS;
          }
      }

    if (!has_active)
      {
        // Reject registration while a previous last-action teardown is still
        // shutting down its IRQ thread.
        if (desc->thread_alive.load (ktl::memory_order_acquire)
            || !list.is_empty ())
          {
            return LX_ERR_BAD_STATE;
          }
        is_first = true;
        desc->mode = mode;
        desc->consecutive_unhandled = 0;
        desc->store_state (irq_state_bits::NONE);
        if (mode == irq_mode::THREADED)
          {
            desc->thread_alive.store (true, ktl::memory_order_release);
          }
      }
    else if (desc->has_any_state (irq_state_bits::STOPPING))
      {
        return LX_ERR_BAD_STATE;
      }

    action->active_calls.store (0, ktl::memory_order_release);
    action->removed = false;
    list.push_back (action);
  }

  if (is_first)
    {
      if (mode == irq_mode::THREADED)
        {
          const lx_status_t spawn_st = irq_spawn_thread (desc);
          if (spawn_st != LX_OK)
            {
              irq_spin_lock_guard guard (&desc->ctrl_lock);
              desc->thread_alive.store (false, ktl::memory_order_release);
              desc->store_state (irq_state_bits::DISABLED);
              (void)desc->actions.get ().erase (*action);
              return spawn_st;
            }
        }

      lx_status_t enable_st = LX_OK;
      {
        irq_spin_lock_guard guard (&desc->ctrl_lock);
        if (!desc->has_any_state (irq_state_bits::FAULT
                                  | irq_state_bits::DISABLED
                                  | irq_state_bits::STOPPING))
          {
            enable_st = desc->controller->enable_line (desc->hwirq);
            if (enable_st != LX_OK)
              {
                (void)desc->controller->disable_line (desc->hwirq);
                action->removed = true;
                desc->set_state_bits (irq_state_bits::DISABLED
                                      | irq_state_bits::STOPPING);
              }
          }
      }

      if (enable_st != LX_OK)
        {
          synchronize_preempt ();
          if (mode == irq_mode::THREADED)
            {
              irq_wake_thread (desc);
            }
          irq_wait_action_quiesced (desc, action);
          if (mode == irq_mode::THREADED)
            {
              irq_wait_thread_exit (desc);
            }
          irq_spin_lock_guard guard (&desc->ctrl_lock);
          LX_ASSERT (action->active_calls.load (ktl::memory_order_acquire)
                     == 0);
          (void)desc->actions.get ().erase (*action);
          return enable_st;
        }
    }

  return LX_OK;
}

lx_status_t
irq_unregister (uint32_t irq, irq_action *action) noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());

  if (irq >= MAX_IRQS || action == nullptr)
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_desc *desc = &g_irq_descs[irq];
  bool is_last = false;
  bool is_threaded = false;

  {
    irq_spin_lock_guard guard (&desc->ctrl_lock);
    if (desc->controller == nullptr)
      {
        return LX_ERR_NOT_FOUND;
      }

    auto &list = desc->actions.get ();
    bool found = false;
    uint32_t remaining = 0;
    for (const irq_action &item : list)
      {
        if (&item == action)
          {
            found = true;
          }
        else if (!item.removed)
          {
            remaining++;
          }
      }

    if (!found || action->removed)
      {
        return LX_ERR_NOT_FOUND;
      }

    action->removed = true;
    is_threaded = (desc->mode == irq_mode::THREADED);

    if (remaining == 0)
      {
        is_last = true;
        (void)desc->controller->disable_line (desc->hwirq);
        desc->set_state_bits (irq_state_bits::DISABLED
                              | irq_state_bits::STOPPING);
      }
  }

  // Wait for all remote CPUs to finish any in-flight HARD_IRQ top-halves.
  synchronize_preempt ();

  if (is_last && is_threaded)
    {
      irq_wake_thread (desc);
    }

  // Wait until any in-flight handler / device_irq_asserted call on this action
  // finishes before unlinking it from desc->actions.
  irq_wait_action_quiesced (desc, action);

  if (is_last && is_threaded)
    {
      irq_wait_thread_exit (desc);
    }

  {
    irq_spin_lock_guard guard (&desc->ctrl_lock);
    LX_ASSERT (action->active_calls.load (ktl::memory_order_acquire) == 0);
    (void)desc->actions.get ().erase (*action);
  }

  return LX_OK;
}

void
irq_disable_sync (uint32_t irq) noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());
  LX_ASSERT (irq < MAX_IRQS);

  irq_desc *desc = &g_irq_descs[irq];
  {
    irq_spin_lock_guard guard (&desc->ctrl_lock);
    if (desc->controller != nullptr)
      {
        (void)desc->controller->disable_line (desc->hwirq);
      }
    desc->set_state_bits (irq_state_bits::DISABLED);
  }

  synchronize_preempt ();
}

lx_status_t
irq_enable (uint32_t irq) noexcept
{
  if (irq >= MAX_IRQS)
    {
      return LX_ERR_INVALID_ARGS;
    }

  irq_desc *desc = &g_irq_descs[irq];
  irq_spin_lock_guard guard (&desc->ctrl_lock);
  if (desc->controller == nullptr)
    {
      return LX_ERR_NOT_FOUND;
    }

  if (desc->has_any_state (irq_state_bits::FAULT | irq_state_bits::STOPPING))
    {
      return LX_ERR_BAD_STATE;
    }

  desc->clear_state_bits (irq_state_bits::DISABLED);
  const lx_status_t st = desc->controller->enable_line (desc->hwirq);
  if (st != LX_OK)
    {
      desc->set_state_bits (irq_state_bits::DISABLED);
    }
  return st;
}

lx_status_t
irq_migrate_off_cpu (cpu_id_t offline_cpu) noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());
  if (offline_cpu >= MAX_CPUS)
    {
      return LX_ERR_INVALID_ARGS;
    }

  cpu_set remaining = cpu_online_snapshot (ktl::memory_order_acquire);
  remaining.clear (offline_cpu);
  const auto fallback = remaining.find_first ();
  if (!fallback.has_value ())
    {
      return LX_ERR_BAD_STATE;
    }

  lx_status_t first_err = LX_OK;
  for (uint32_t irq = 0; irq < MAX_IRQS; ++irq)
    {
      irq_desc *desc = &g_irq_descs[irq];
      irq_spin_lock_guard guard (&desc->ctrl_lock);
      if (desc->controller == nullptr || !desc->affinity.test (offline_cpu))
        {
          continue;
        }

      cpu_set next = desc->affinity;
      next.clear (offline_cpu);
      if (next.empty ())
        {
          next.set (*fallback);
        }

      const lx_status_t st
          = desc->controller->set_affinity (desc->hwirq, next);
      if (st == LX_OK)
        {
          desc->affinity = next;
        }
      else if (st != LX_ERR_NOT_SUPPORTED && first_err == LX_OK)
        {
          first_err = st;
        }
    }

  return first_err;
}

bool
irq_msi_is_supported () noexcept
{
  irq_spin_lock_guard guard (&g_ctrl_registry_lock);
  for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
    {
      if (g_controllers[i] != nullptr && g_controllers[i]->msi_is_supported ())
        {
          return true;
        }
    }
  return false;
}

lx::result<irq_msi_block>
irq_msi_alloc_block (uint32_t count, bool is_msix) noexcept
{
  irq_controller *msi_ctrl = nullptr;
  {
    irq_spin_lock_guard guard (&g_ctrl_registry_lock);
    for (size_t i = 0; i < MAX_IRQ_CONTROLLERS; ++i)
      {
        if (g_controllers[i] != nullptr
            && g_controllers[i]->msi_is_supported ())
          {
            msi_ctrl = g_controllers[i];
            break;
          }
      }
  }
  if (msi_ctrl == nullptr)
    {
      return lx::error (LX_ERR_NOT_SUPPORTED);
    }
  return msi_ctrl->msi_alloc_block (count, is_msix);
}

void
irq_msi_free_block (irq_msi_block *block) noexcept
{
  LX_ASSERT (block != nullptr);
  if (!block->allocated)
    {
      return;
    }
  irq_controller *ctrl = irq_lookup_controller (block->base_irq);
  LX_ASSERT (ctrl != nullptr);
  ctrl->msi_free_block (block);
}

lx_status_t
irq_msi_mask_unmask (const irq_msi_block *block, uint32_t msi_id,
                     bool mask) noexcept
{
  if (block == nullptr || !block->allocated || msi_id >= block->num_irqs)
    {
      return LX_ERR_INVALID_ARGS;
    }
  irq_controller *ctrl = irq_lookup_controller (block->base_irq);
  if (ctrl == nullptr)
    {
      return LX_ERR_NOT_FOUND;
    }
  return ctrl->msi_mask_unmask (block, msi_id, mask);
}

// ---- Hard-IRQ top-half dispatch ----

void
irq_dispatch (uint32_t irq) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  LX_DEBUG_ASSERT (in_hard_irq ());

  if (irq >= MAX_IRQS) [[unlikely]]
    {
      return;
    }

  irq_desc *desc = &g_irq_descs[irq];
  bool should_wake_thread = false;
  bool run_direct = false;

  {
    desc->ctrl_lock.acquire_irqs_disabled ();
    irq_controller *ctrl = desc->controller;
    desc->stats.count++;

    const irq_state_bits cur = desc->load_state (ktl::memory_order_relaxed);
    if (ctrl == nullptr
        || (cur
            & (irq_state_bits::FAULT | irq_state_bits::DISABLED
               | irq_state_bits::STOPPING))
               != irq_state_bits::NONE) [[unlikely]]
      {
        desc->stats.spurious++;
        if (ctrl != nullptr)
          {
            if (desc->trigger == irq_trigger_mode::LEVEL)
              {
                (void)ctrl->disable_line (desc->hwirq);
              }
            ctrl->eoi (desc->hwirq);
          }
        desc->ctrl_lock.release_keep_irqs_disabled ();
        return;
      }

    if (desc->mode == irq_mode::HARD_IRQ_DIRECT)
      {
        run_direct = true;
        if (desc->trigger == irq_trigger_mode::EDGE)
          {
            ctrl->eoi (desc->hwirq);
          }
        desc->ctrl_lock.release_keep_irqs_disabled ();
      }
    else
      {
        // Threaded IRQ top-half (v9 spec §2.3):
        // Level-triggered: mask line before EOI so it will not re-fire while
        // the IRQ thread drains the device; on mask failure escalate to FAULT.
        if (desc->trigger == irq_trigger_mode::LEVEL)
          {
            const lx_status_t mask_st = ctrl->mask (desc->hwirq);
            ctrl->eoi (desc->hwirq);
            if (mask_st != LX_OK) [[unlikely]]
              {
                (void)ctrl->disable_line (desc->hwirq);
                desc->stats.storm_trips++;
                desc->set_state_bits (irq_state_bits::FAULT
                                      | irq_state_bits::DISABLED
                                      | irq_state_bits::PENDING);
                desc->ctrl_lock.release_keep_irqs_disabled ();
                irq_wake_thread (desc);
                return;
              }
          }
        else
          {
            ctrl->eoi (desc->hwirq);
          }

        desc->set_state_bits (irq_state_bits::PENDING);
        should_wake_thread = true;
        desc->ctrl_lock.release_keep_irqs_disabled ();
      }
  }

  if (should_wake_thread)
    {
      irq_wake_thread (desc);
      return;
    }

  if (run_direct)
    {
      const bool handled = invoke_actions_unlocked (desc);

      desc->ctrl_lock.acquire_irqs_disabled ();
      if (!handled) [[unlikely]]
        {
          desc->stats.unhandled++;
          if (++desc->consecutive_unhandled >= IRQ_UNHANDLED_STORM_LIMIT)
            {
              (void)desc->controller->disable_line (desc->hwirq);
              desc->stats.storm_trips++;
              desc->set_state_bits (irq_state_bits::FAULT
                                    | irq_state_bits::DISABLED);
            }
        }
      else
        {
          desc->consecutive_unhandled = 0;
        }
      if (desc->trigger == irq_trigger_mode::LEVEL)
        {
          desc->controller->eoi (desc->hwirq);
        }
      desc->ctrl_lock.release_keep_irqs_disabled ();
    }
}

void
irq_dispatch_hwirq (irq_controller *ctrl, uint32_t hwirq) noexcept
{
  LX_DEBUG_ASSERT (ctrl != nullptr);
  if (hwirq >= ctrl->irq_count ()) [[unlikely]]
    {
      return;
    }
  irq_dispatch (ctrl->base_irq () + hwirq);
}

void
irq_note_spurious (uint32_t irq) noexcept
{
  LX_DEBUG_ASSERT (arch_irqs_disabled ());
  if (irq >= MAX_IRQS)
    {
      return;
    }
  irq_desc *desc = &g_irq_descs[irq];
  desc->ctrl_lock.acquire_irqs_disabled ();
  desc->stats.spurious++;
  desc->ctrl_lock.release_keep_irqs_disabled ();
}

// ---- Threaded IRQ worker loop (exact v9 spec §2.3 state machine) ----

void
irq_thread_loop (irq_desc *desc) noexcept
{
  LX_DEBUG_ASSERT (can_sleep ());
  LX_ASSERT (desc != nullptr);

  bool force_drain = false;
  uint32_t consecutive_drains = 0;
  uint32_t storm_epochs = 0;

  while (true)
    {
      if (!force_drain)
        {
          irq_wait_pending (desc);
        }

      irq_state_bits st
          = desc->fetch_clear_state_bits (irq_state_bits::PENDING);

      while (force_drain
             || (st & irq_state_bits::PENDING) != irq_state_bits::NONE)
        {
          force_drain = false;
          if ((st & irq_state_bits::STOPPING) != irq_state_bits::NONE)
            {
              break;
            }

          const bool handled = invoke_actions_unlocked (desc);
          {
            irq_spin_lock_guard guard (&desc->ctrl_lock);
            desc->stats.thread_runs++;
            if (!handled)
              {
                desc->stats.unhandled++;
              }
          }

          st = desc->fetch_clear_state_bits (irq_state_bits::PENDING);

          if (++consecutive_drains >= IRQ_DRAIN_BUDGET)
            {
              consecutive_drains = 0;
              if (++storm_epochs >= IRQ_STORM_LIMIT)
                {
                  irq_spin_lock_guard guard (&desc->ctrl_lock);
                  (void)desc->controller->disable_line (desc->hwirq);
                  desc->stats.storm_trips++;
                  desc->set_state_bits (irq_state_bits::FAULT
                                        | irq_state_bits::DISABLED);
                  break;
                }
              if ((st & irq_state_bits::STOPPING) != irq_state_bits::NONE)
                {
                  break;
                }
              // Line stays masked while backing off so lower-priority tasks
              // make guaranteed forward progress.
              irq_backoff_sleep (IRQ_BACKOFF_MS);
            }
        }

      if ((st & irq_state_bits::STOPPING) != irq_state_bits::NONE)
        {
          break;
        }

      if (desc->trigger == irq_trigger_mode::LEVEL)
        {
          if ((st & (irq_state_bits::FAULT | irq_state_bits::DISABLED))
              == irq_state_bits::NONE)
            {
              // Poll device status outside ctrl_lock; preserve
              // consecutive_drains across retries so IRQ_DRAIN_BUDGET holds.
              if (any_device_irq_asserted_unlocked (desc))
                {
                  force_drain = true;
                  continue;
                }

              bool should_retry = false;
              bool should_stop = false;
              {
                irq_spin_lock_guard guard (&desc->ctrl_lock);
                const irq_state_bits cur = desc->load_state ();
                if ((cur & irq_state_bits::STOPPING) != irq_state_bits::NONE)
                  {
                    should_stop = true;
                  }
                else if ((cur & irq_state_bits::PENDING)
                         != irq_state_bits::NONE)
                  {
                    should_retry = true;
                  }
                else if ((cur
                          & (irq_state_bits::FAULT | irq_state_bits::DISABLED))
                         == irq_state_bits::NONE)
                  {
                    const lx_status_t unmask_st
                        = desc->controller->unmask (desc->hwirq);
                    if (unmask_st != LX_OK) [[unlikely]]
                      {
                        (void)desc->controller->disable_line (desc->hwirq);
                        desc->stats.storm_trips++;
                        desc->set_state_bits (irq_state_bits::FAULT
                                              | irq_state_bits::DISABLED);
                      }
                  }
              }
              if (should_stop)
                {
                  break;
                }
              if (should_retry)
                {
                  continue;
                }
            }
        }

      // Reset storm counters ONLY once device is genuinely quiescent and this
      // thread is about to sleep.
      consecutive_drains = 0;
      storm_epochs = 0;
    }

  desc->thread_alive.store (false, ktl::memory_order_release);
  irq_notify_thread_exit (desc);
}
