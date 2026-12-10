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
// Host programmable interrupt controller simulator and pthread-backed
// threaded-IRQ runtime hooks for ASan/UBSan/TSan verification.

#ifndef TESTS_HOST_IRQ_HOST_H
#define TESTS_HOST_IRQ_HOST_H

#include <stdint.h>

#include <ktl/array.h>
#include <ktl/atomic.h>
#include <ktl/string_view.h>
#include <lume/cpu_set.h>
#include <lume/irq.h>
#include <lume/irq_controller.h>

inline constexpr uint32_t HOST_PIC_MAX_LINES = 64;

struct host_pic_line
{
  ktl::atomic<bool> masked{ true };
  ktl::atomic<bool> enabled{ false };
  ktl::atomic<bool> fail_mask{ false };
  ktl::atomic<bool> fail_unmask{ false };
  ktl::atomic<bool> fail_enable{ false };
  ktl::atomic<uint64_t> mask_count{ 0 };
  ktl::atomic<uint64_t> unmask_count{ 0 };
  ktl::atomic<uint64_t> eoi_count{ 0 };
  ktl::atomic<uint64_t> disable_count{ 0 };
  ktl::atomic<uint64_t> enable_count{ 0 };
  ktl::atomic<uint8_t> trigger{ 0 };
  ktl::atomic<uint8_t> polarity{ 0 };
  cpu_set affinity{};
};

class host_pic final : public irq_controller
{
public:
  constexpr host_pic () noexcept = default;
  ~host_pic () = default;

  [[nodiscard]] lx_status_t init (ktl::string_view name, uint32_t base_irq,
                                  uint32_t num_lines) noexcept;
  void teardown () noexcept;

  lx_status_t mask (uint32_t hwirq) noexcept override;
  lx_status_t unmask (uint32_t hwirq) noexcept override;
  void eoi (uint32_t hwirq) noexcept override;
  lx_status_t disable_line (uint32_t hwirq) noexcept override;
  lx_status_t enable_line (uint32_t hwirq) noexcept override;
  lx_status_t configure (uint32_t hwirq, irq_trigger_mode mode,
                         irq_polarity pol) noexcept override;
  lx_status_t set_affinity (uint32_t hwirq,
                            const cpu_set &targets) noexcept override;
  void init_cpu () noexcept override;
  void shutdown_cpu () noexcept override;
  lx_status_t suspend_cpu () noexcept override;
  lx_status_t resume_cpu () noexcept override;

  [[nodiscard]] bool msi_is_supported () const noexcept override;
  [[nodiscard]] lx::result<irq_msi_block>
  msi_alloc_block (uint32_t count, bool is_msix) noexcept override;
  void msi_free_block (irq_msi_block *block) noexcept override;
  lx_status_t msi_mask_unmask (const irq_msi_block *block, uint32_t msi_id,
                               bool do_mask) noexcept override;

  ktl::array<host_pic_line, HOST_PIC_MAX_LINES> lines{};
  ktl::atomic<uint64_t> init_cpu_count{ 0 };
  ktl::atomic<uint64_t> shutdown_cpu_count{ 0 };
  ktl::atomic<uint64_t> suspend_cpu_count{ 0 };
  ktl::atomic<uint64_t> resume_cpu_count{ 0 };
  ktl::atomic<bool> msi_enabled{ false };
  ktl::array<bool, HOST_PIC_MAX_LINES> msi_used{};
};

// Initializes a host_pic covering [base_irq, base_irq + num_lines) and
// registers it via irq_register_controller ().
[[nodiscard]] lx_status_t host_pic_init (host_pic *pic, ktl::string_view name,
                                         uint32_t base_irq,
                                         uint32_t num_lines) noexcept;

void host_pic_teardown (host_pic *pic) noexcept;

// Simulates a hardware interrupt arriving on the current CPU (runs irq_enter,
// irq_dispatch_hwirq, irq_exit with IRQs disabled).
void host_irq_inject_on_current_cpu (host_pic *pic, uint32_t hwirq) noexcept;

// Diagnostic counters for strong-overridden weak hooks.
[[nodiscard]] uint64_t host_irq_backoff_count () noexcept;
void host_irq_reset_backoff_count () noexcept;

// Sets the logical CPU id that newly spawned host irq/<n> threads bind to.
void host_irq_set_worker_cpu (cpu_id_t cid) noexcept;

// Injects a failure status returned by irq_spawn_thread () (LX_OK disables).
void host_irq_set_spawn_fail (lx_status_t st) noexcept;

#endif // TESTS_HOST_IRQ_HOST_H
