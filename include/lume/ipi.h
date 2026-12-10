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
// Machine-independent inter-processor interrupt (IPI) send and local dispatch.

#ifndef LUME_IPI_H
#define LUME_IPI_H

#include <lume/arch_cpu.h>
#include <lume/cpu_set.h>

// Sends an IPI with `reason` to all CPUs in `targets` (empty set is a no-op).
void ipi_send (const cpu_set &targets, ipi_reason reason) noexcept;

// Sends an IPI with `reason` to a single logical CPU.
void ipi_send_cpu (cpu_id_t cpu, ipi_reason reason) noexcept;

// Drains cur_cpu ()->ipi_pending and dispatches all pending IPI reasons on the
// calling CPU.  Caller MUST be in HARD_IRQ context with local IRQs disabled.
void ipi_handle_local () noexcept;

// ---- Reserved strong-override contract hooks for UVM / pmap ----

// Invoked from ipi_handle_local () on ipi_reason::TLB_SHOOTDOWN.
void pmap_tlb_shootdown_ipi () noexcept;

// Invoked from ipi_handle_local () on ipi_reason::SYNC_ICACHE after local
// instruction-cache invalidation (allows pmap shootdown ack protocol).
void pmap_sync_icache_ipi () noexcept;

#endif // LUME_IPI_H
