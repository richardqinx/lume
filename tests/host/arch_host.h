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
// Host test harness control interface for arch_host simulated CPUs.

#ifndef TESTS_HOST_ARCH_HOST_H
#define TESTS_HOST_ARCH_HOST_H

#include <stdint.h>

#include <lume/cpu_local.h>

using host_ipi_handler_t = void (*) (cpu_local *self, ipi_reason reason);

// Registers the callback invoked when a simulated CPU drains ipi_pending.
void host_set_ipi_handler (host_ipi_handler_t handler) noexcept;

// Explicitly enables simulated local interrupts on the current worker thread
// and drains any pending IPIs immediately.
void host_enable_irqs () noexcept;

// Enters/exits a simulated hard-IRQ scope on the current worker thread.
void host_enter_hard_irq () noexcept;
void host_exit_hard_irq () noexcept;

// Diagnostics counters for TLB/I-cache hooks.
[[nodiscard]] uint64_t host_tlb_flush_count () noexcept;
[[nodiscard]] uint64_t host_icache_sync_count () noexcept;

#endif // TESTS_HOST_ARCH_HOST_H
