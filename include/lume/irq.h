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
// Machine-independent IRQ lifecycle, shared IRQ descriptors, threaded IRQ
// state machine, and exception dispatch contract hooks.

#ifndef LUME_IRQ_H
#define LUME_IRQ_H

#include <stdint.h>

#include <kbl/enum_bits.h>
#include <kbl/inline_function.h>
#include <kbl/intrusive_double_list.h>
#include <kbl/lazy_init.h>
#include <ktl/atomic.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <ktl/utility.h>
#include <lume/compiler.h>
#include <lume/cpu_local.h>
#include <lume/irq_controller.h>
#include <lume/spin_lock.h>
#include <lume/status.h>
#include <lume/thread_annotations.h>

struct arch_trap_frame;

// Level-triggered threaded IRQ storm protection budgets (v9 spec §2.3).
inline constexpr uint32_t IRQ_DRAIN_BUDGET = 64;
inline constexpr uint32_t IRQ_STORM_LIMIT = 16;
inline constexpr uint32_t IRQ_BACKOFF_MS = 2;
inline constexpr uint32_t IRQ_UNHANDLED_STORM_LIMIT = 1000;

// Architecture-independent page fault access/state flags for
// vm_handle_page_fault ().
enum class LX_FLAG_ENUM vm_pf_flags : uint32_t
{
  NONE = 0,
  READ = 1u << 0,
  WRITE = 1u << 1,
  EXEC = 1u << 2,
  PRESENT = 1u << 3,
};
KBL_ENABLE_ENUM_BITS (vm_pf_flags)

enum class irq_return : uint8_t
{
  NONE = 0,
  HANDLED = 1,
};

enum class irq_mode : uint8_t
{
  THREADED = 0,        // Default device IRQ: mask/ACK top-half + IRQ thread
  HARD_IRQ_DIRECT = 1, // Restricted whitelist: runs directly in HARD_IRQ
};

enum class LX_FLAG_ENUM irq_state_bits : uint32_t
{
  NONE = 0,
  PENDING = 1u << 0,  // Hardware IRQ arrived; IRQ thread must drain device
  STOPPING = 1u << 1, // Unregistering last action; IRQ thread must exit
  FAULT = 1u << 2,    // Mask/unmask failed or storm tripped; NEVER unmask
  DISABLED = 1u << 3, // Hardware IRQ line is disabled at controller
};
KBL_ENABLE_ENUM_BITS (irq_state_bits)

struct irq_desc;

// Caller-owned handler registration node (zero heap allocation).
// Multiple irq_action nodes may share a single irq_desc when `shared == true`.
struct irq_action : public kbl::doubly_linked_listable<irq_action *>
{
  using handler_t = kbl::inline_function<irq_return (uint32_t)>;
  using asserted_t = kbl::inline_function<bool ()>;

  ktl::string_view name{};
  handler_t handler{};
  asserted_t device_irq_asserted{};

  // Number of in-flight handler/asserted calls on this action.  Modified only
  // under the owning irq_desc::ctrl_lock; prevents unlinking while active.
  ktl::atomic<uint32_t> active_calls{ 0 };
  bool removed = false;
  bool shared = false;
};

using irq_action_list = kbl::doubly_linked_list<irq_action *>;

struct irq_stats
{
  uint64_t count = 0;
  uint64_t spurious = 0;
  uint64_t unhandled = 0;
  uint64_t storm_trips = 0;
  uint64_t thread_runs = 0;
};

// Per-IRQ descriptor (Level 5a independent ctrl_lock; zero global hot lock).
struct alignas (CACHE_LINE_SIZE) irq_desc
{
  // Level 5a leaf lock: serializes ALL controller->mask/unmask/disable_line/
  // enable_line calls, FAULT|DISABLED|STOPPING transitions, and action list
  // mutations.  NEVER held across driver callbacks.
  irq_spin_lock ctrl_lock;

  irq_controller *controller = nullptr;
  // Explicit-lifetime kbl::doubly_linked_list initialized when a controller
  // binds this IRQ slot (preserves constinit zero-.init_array static storage).
  kbl::lazy_init<irq_action_list, kbl::lazy_init_check::NONE>
      actions TA_GUARDED (ctrl_lock){};
  irq_stats stats TA_GUARDED (ctrl_lock){};
  cpu_set affinity TA_GUARDED (ctrl_lock){};

  ktl::atomic<uint32_t> irq_state{ 0 };
  ktl::atomic<bool> thread_alive{ false };

  uint32_t irq = 0;
  uint32_t hwirq = 0;
  uint32_t consecutive_unhandled TA_GUARDED (ctrl_lock) = 0;
  irq_trigger_mode trigger = irq_trigger_mode::EDGE;
  irq_polarity polarity = irq_polarity::HIGH;
  irq_mode mode = irq_mode::THREADED;

  [[nodiscard]] irq_state_bits
  load_state (ktl::memory_order order
              = ktl::memory_order_acquire) const noexcept
  {
    return static_cast<irq_state_bits> (irq_state.load (order));
  }

  [[nodiscard]] bool
  has_any_state (irq_state_bits bits,
                 ktl::memory_order order
                 = ktl::memory_order_acquire) const noexcept
  {
    return (load_state (order) & bits) != irq_state_bits::NONE;
  }

  void
  store_state (irq_state_bits bits,
               ktl::memory_order order = ktl::memory_order_release) noexcept
  {
    irq_state.store (ktl::to_underlying (bits), order);
  }

  void
  set_state_bits (irq_state_bits bits,
                  ktl::memory_order order = ktl::memory_order_release) noexcept
  {
    irq_state.fetch_or (ktl::to_underlying (bits), order);
  }

  void
  clear_state_bits (irq_state_bits bits, ktl::memory_order order
                                         = ktl::memory_order_release) noexcept
  {
    irq_state.fetch_and (~ktl::to_underlying (bits), order);
  }

  [[nodiscard]] irq_state_bits
  fetch_clear_state_bits (irq_state_bits bits,
                          ktl::memory_order order
                          = ktl::memory_order_acq_rel) noexcept
  {
    return static_cast<irq_state_bits> (
        irq_state.fetch_and (~ktl::to_underlying (bits), order));
  }
};

// ---- Hard-IRQ entry / exit lifecycle ----

// Enters HARD_IRQ context on the calling CPU (local IRQs must be disabled).
void irq_enter () noexcept;

// Exits HARD_IRQ context on the calling CPU (local IRQs must be disabled).
// If returning to outermost preemptible context with pending resched_flags,
// invokes sched_preempt_from_irq ().
void irq_exit (bool prev_irqs_enabled) noexcept;

// ---- IRQ registration, configuration, and synchronization ----

[[nodiscard]] irq_desc *irq_get_desc (uint32_t irq) noexcept;

[[nodiscard]] lx_status_t irq_configure (uint32_t irq, irq_trigger_mode mode,
                                         irq_polarity polarity) noexcept;

[[nodiscard]] lx_status_t irq_set_affinity (uint32_t irq,
                                            const cpu_set &targets) noexcept;

// Registers `action` onto global `irq` (enabling the line and spawning the
// threaded IRQ worker when registering the first action on a THREADED line).
// Caller must be in THREAD context (can_sleep () == true).
[[nodiscard]] lx_status_t irq_register (uint32_t irq, irq_action *action,
                                        irq_mode mode
                                        = irq_mode::THREADED) noexcept;

// Unregisters `action` from global `irq`, synchronizing with any in-flight
// HARD_IRQ top halves (via synchronize_preempt ()) and in-flight handler calls
// (and waiting for the IRQ thread to exit if this was the last action).
// Caller must be in THREAD context (can_sleep () == true).
[[nodiscard]] lx_status_t irq_unregister (uint32_t irq,
                                          irq_action *action) noexcept;

// Disables hardware IRQ line under ctrl_lock and waits for all CPUs to exit
// any in-flight HARD_IRQ top-half via synchronize_preempt ().
// Caller must be in THREAD context (can_sleep () == true).
void irq_disable_sync (uint32_t irq) noexcept;

// Re-enables a previously disabled IRQ line (fails with LX_ERR_BAD_STATE if
// FAULT or STOPPING is set).
[[nodiscard]] lx_status_t irq_enable (uint32_t irq) noexcept;

// Migrates all active IRQs targeting `offline_cpu` onto remaining online CPUs
// before `offline_cpu` halts.  Caller must be in THREAD context.
[[nodiscard]] lx_status_t irq_migrate_off_cpu (cpu_id_t offline_cpu) noexcept;

// ---- MSI / MSI-X allocation and masking helpers ----

[[nodiscard]] bool irq_msi_is_supported () noexcept;
[[nodiscard]] lx::result<irq_msi_block>
irq_msi_alloc_block (uint32_t count, bool is_msix) noexcept;
void irq_msi_free_block (irq_msi_block *block) noexcept;
[[nodiscard]] lx_status_t irq_msi_mask_unmask (const irq_msi_block *block,
                                               uint32_t msi_id,
                                               bool mask) noexcept;

// ---- Hard-IRQ dispatch & IRQ thread entry points ----

// Dispatches an external hardware interrupt (called inside irq_enter/irq_exit).
void irq_dispatch (uint32_t irq) noexcept;
void irq_dispatch_hwirq (irq_controller *ctrl, uint32_t hwirq) noexcept;

// Records a controller-level spurious interrupt on `irq` (if in range).
void irq_note_spurious (uint32_t irq) noexcept;

// Main execution loop for a per-line irq/<num> kernel thread (THREAD context).
void irq_thread_loop (irq_desc *desc) noexcept;

// ---- Reserved strong-override contract hooks (scheduler / wait_queue / VM) --

// Invoked from irq_exit () when returning to outermost preemptible context
// with resched_flags != 0.
void sched_preempt_from_irq () noexcept;

// Threaded IRQ wait/wake/backoff/lifecycle hooks overridden by wait_queue +
// scheduler/ktask once linked.
void irq_wake_thread (irq_desc *desc) noexcept;
void irq_wait_pending (irq_desc *desc) noexcept;
void irq_backoff_sleep (uint32_t backoff_ms) noexcept;

// Spawns a dedicated THREAD-context worker running irq_thread_loop (desc).
// Weak default returns LX_ERR_NOT_SUPPORTED until the scheduler layer links.
[[nodiscard]] lx_status_t irq_spawn_thread (irq_desc *desc) noexcept;
void irq_notify_thread_exit (irq_desc *desc) noexcept;
void irq_wait_thread_exit (irq_desc *desc) noexcept;

// Wait/notify hooks for irq_unregister () waiting on action->active_calls == 0.
void irq_notify_action_quiesced (irq_desc *desc) noexcept;
void irq_wait_action_quiesced (irq_desc *desc,
                               const irq_action *action) noexcept;

// Synchronous exception hooks overridden by UVM / syscall / signal / user_copy.
[[nodiscard]] lx_status_t
vm_handle_page_fault (uintptr_t fault_addr, vm_pf_flags fault_flags,
                      bool from_user, arch_trap_frame *frame) noexcept;
void arch_syscall_dispatch (arch_trap_frame *frame) noexcept;
[[nodiscard]] lx_status_t
arch_user_exception_dispatch (uint32_t exc_code, uintptr_t fault_addr,
                              arch_trap_frame *frame) noexcept;
[[nodiscard]] ktl::optional<uintptr_t>
arch_kernel_fixup_lookup (uintptr_t pc) noexcept;

#endif // LUME_IRQ_H
