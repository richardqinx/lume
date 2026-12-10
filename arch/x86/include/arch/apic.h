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
// x86-64 Local APIC (xAPIC/x2APIC) and IOAPIC driver interfaces.

#ifndef ARCH_X86_APIC_H
#define ARCH_X86_APIC_H

#include <stdint.h>

#include <lume/cpu_set.h>
#include <lume/status.h>

// Read-only logical cpu_id -> physical APIC ID mapping (avoids remote Zone 2
// cache-line touches during IPI delivery and IOAPIC routing).
void x86_register_apic_id (cpu_id_t cpu_id, uint32_t apic_id) noexcept;
[[nodiscard]] uint32_t x86_cpu_to_apic_id (cpu_id_t cpu_id) noexcept;

// Initializes global LAPIC mode (xAPIC MMIO or x2APIC MSR) and registers the
// LAPIC one-shot/TSC-Deadline backend with x86_timer_register_hw_ops ().
void lapic_init_early (uintptr_t mmio_vaddr, bool use_x2apic,
                       bool has_tsc_deadline, uint64_t bus_freq_hz) noexcept;

// Per-CPU Local APIC enable (SVR, TPR, LVT timer/error) and offline mask.
void lapic_init_cpu () noexcept;
void lapic_shutdown_cpu () noexcept;

// Sends End-Of-Interrupt to the calling CPU's Local APIC.
void lapic_eoi () noexcept;

// Registers an IOAPIC unit discovered via ACPI MADT (covering GSI range
// [gsi_base, gsi_base + max_redir)) as an irq_controller.
[[nodiscard]] lx_status_t ioapic_register (uintptr_t mmio_vaddr,
                                           uint32_t gsi_base,
                                           uint32_t num_entries) noexcept;

#endif // ARCH_X86_APIC_H
