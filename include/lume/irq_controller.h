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
// Hardware interrupt controller virtual base interface and multi-domain IRQ
// routing registry.

#ifndef LUME_IRQ_CONTROLLER_H
#define LUME_IRQ_CONTROLLER_H

#include <stdint.h>

#include <ktl/string_view.h>
#include <lume/cpu_set.h>
#include <lume/result.h>
#include <lume/status.h>

#ifdef CONFIG_MAX_IRQS
inline constexpr uint32_t MAX_IRQS = CONFIG_MAX_IRQS;
#else
inline constexpr uint32_t MAX_IRQS = 512;
#endif

inline constexpr uint32_t MAX_IRQ_CONTROLLERS = 16;

static_assert (MAX_IRQS >= 64 && MAX_IRQS <= 65536);

enum class irq_trigger_mode : uint8_t
{
  EDGE = 0,
  LEVEL = 1,
};

enum class irq_polarity : uint8_t
{
  HIGH = 0,
  LOW = 1,
};

// Contiguous MSI / MSI-X vector allocation block (reserved for PCIe / IMSIC /
// LAPIC MSI backends).
struct irq_msi_block
{
  uintptr_t target_addr = 0;
  uint32_t target_data = 0;
  uint32_t base_irq = 0;
  uint32_t num_irqs = 0;
  bool is_msix = false;
  bool allocated = false;
};

// Polymorphic hardware interrupt controller base class owning global IRQ domain
// [base_irq (), base_irq () + irq_count ()).
//
// Concrete controllers (RISC-V PLIC/APLIC, x86 IOAPIC, host simulator) inherit
// from irq_controller and live in static constinit storage; the non-virtual
// protected destructor prevents base-pointer deletion and avoids operator
// delete dependencies in freestanding kernel builds.
class irq_controller
{
public:
  constexpr irq_controller () noexcept = default;
  constexpr irq_controller (ktl::string_view name, uint32_t base_irq,
                            uint32_t irq_count) noexcept
      : m_name (name), m_base_irq (base_irq), m_irq_count (irq_count)
  {
  }

  irq_controller (const irq_controller &) = delete;
  irq_controller &operator= (const irq_controller &) = delete;
  irq_controller (irq_controller &&) = delete;
  irq_controller &operator= (irq_controller &&) = delete;

  // Mandatory hardware operations.
  [[nodiscard]] virtual lx_status_t mask (uint32_t hwirq) noexcept = 0;
  [[nodiscard]] virtual lx_status_t unmask (uint32_t hwirq) noexcept = 0;
  virtual void eoi (uint32_t hwirq) noexcept = 0;

  // Optional line enable/disable hooks.  `enable_line ()` must leave the
  // hardware line both enabled and unmasked.
  [[nodiscard]] virtual lx_status_t
  disable_line (uint32_t hwirq) noexcept
  {
    return mask (hwirq);
  }

  [[nodiscard]] virtual lx_status_t
  enable_line (uint32_t hwirq) noexcept
  {
    return unmask (hwirq);
  }

  // Optional trigger/polarity configuration and SMP routing affinity hooks.
  [[nodiscard]] virtual lx_status_t
  configure (uint32_t, irq_trigger_mode, irq_polarity) noexcept
  {
    return LX_OK;
  }

  [[nodiscard]] virtual lx_status_t
  set_affinity (uint32_t, const cpu_set &) noexcept
  {
    return LX_ERR_NOT_SUPPORTED;
  }

  // Optional per-CPU bringup / offline lifecycle hooks.
  virtual void
  init_cpu () noexcept
  {
  }

  virtual void
  shutdown_cpu () noexcept
  {
  }

  // Optional per-CPU power suspend / resume hooks.
  [[nodiscard]] virtual lx_status_t
  suspend_cpu () noexcept
  {
    return LX_OK;
  }

  [[nodiscard]] virtual lx_status_t
  resume_cpu () noexcept
  {
    return LX_OK;
  }

  // Optional MSI / MSI-X backend hooks.
  [[nodiscard]] virtual bool
  msi_is_supported () const noexcept
  {
    return false;
  }

  [[nodiscard]] virtual lx::result<irq_msi_block>
  msi_alloc_block (uint32_t, bool) noexcept
  {
    return lx::error (LX_ERR_NOT_SUPPORTED);
  }

  virtual void
  msi_free_block (irq_msi_block *) noexcept
  {
  }

  [[nodiscard]] virtual lx_status_t
  msi_mask_unmask (const irq_msi_block *, uint32_t, bool) noexcept
  {
    return LX_ERR_NOT_SUPPORTED;
  }

  [[nodiscard]] ktl::string_view
  name () const noexcept
  {
    return m_name;
  }

  [[nodiscard]] uint32_t
  base_irq () const noexcept
  {
    return m_base_irq;
  }

  [[nodiscard]] uint32_t
  irq_count () const noexcept
  {
    return m_irq_count;
  }

protected:
  ~irq_controller () = default;

  void
  set_domain (ktl::string_view name, uint32_t base_irq,
              uint32_t irq_count) noexcept
  {
    m_name = name;
    m_base_irq = base_irq;
    m_irq_count = irq_count;
  }

private:
  ktl::string_view m_name{};
  uint32_t m_base_irq = 0;
  uint32_t m_irq_count = 0;
};

// Registers a hardware interrupt controller for [ctrl->base_irq (),
// ctrl->base_irq () + ctrl->irq_count ()) and binds the corresponding irq_desc
// slots.
[[nodiscard]] lx_status_t
irq_register_controller (irq_controller *ctrl) noexcept;

// Unregisters a controller (requires all IRQs in its domain to have no active
// actions) and clears its irq_desc bindings.
void irq_unregister_controller (irq_controller *ctrl) noexcept;

// Looks up the controller owning global `irq` (or nullptr if unmapped).
[[nodiscard]] irq_controller *irq_lookup_controller (uint32_t irq) noexcept;

// Per-CPU bringup / offline / suspend / resume lifecycle fan-out across all
// registered controllers.
void irq_init_controllers_percpu () noexcept;
void irq_shutdown_controllers_percpu () noexcept;
[[nodiscard]] lx_status_t irq_suspend_controllers_percpu () noexcept;
[[nodiscard]] lx_status_t irq_resume_controllers_percpu () noexcept;

#endif // LUME_IRQ_CONTROLLER_H
