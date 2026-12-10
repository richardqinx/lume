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
// x86-64 ACPI MADT interrupt topology discovery and ISA IRQ override routing.

#ifndef ARCH_X86_ACPI_IRQ_H
#define ARCH_X86_ACPI_IRQ_H

#include <stdint.h>

#include <kbl/inline_function.h>
#include <ktl/array.h>
#include <lib/acpi_lite/acpi_lite.h>
#include <lume/cpu_set.h>
#include <lume/irq_controller.h>
#include <lume/result.h>
#include <lume/status.h>

inline constexpr uint32_t X86_MAX_MADT_IOAPICS = 8;
inline constexpr uint32_t X86_MAX_ISA_OVERRIDES = 16;

struct x86_madt_ioapic_info
{
  uint8_t id = 0;
  uint32_t gsi_base = 0;
  uint64_t mmio_paddr = 0;
};

struct x86_madt_isa_override
{
  uint8_t isa_irq = 0;
  uint32_t gsi = 0;
  irq_trigger_mode trigger = irq_trigger_mode::EDGE;
  irq_polarity polarity = irq_polarity::HIGH;
};

struct x86_isa_irq_route
{
  uint32_t gsi = 0;
  irq_trigger_mode trigger = irq_trigger_mode::EDGE;
  irq_polarity polarity = irq_polarity::HIGH;
};

struct x86_madt_irq_info
{
  uint64_t lapic_mmio_paddr = 0;
  bool has_legacy_pic = false;
  ktl::array<uint32_t, MAX_CPUS> cpu_apic_ids{};
  uint32_t cpu_count = 0;
  ktl::array<x86_madt_ioapic_info, X86_MAX_MADT_IOAPICS> ioapics{};
  uint32_t ioapic_count = 0;
  ktl::array<x86_madt_isa_override, X86_MAX_ISA_OVERRIDES> isa_overrides{};
  uint32_t isa_override_count = 0;
};

// Pure MADT parser (safe to unit test offline on host without x86 hardware).
[[nodiscard]] lx::result<x86_madt_irq_info>
x86_madt_parse (const acpi_lite::acpi_parser_interface &parser) noexcept;

// Resolves a legacy ISA IRQ (0..15) through MADT Interrupt Source Overrides,
// falling back to identity mapping (GSI = isa_irq, Edge, Active-High).
[[nodiscard]] x86_isa_irq_route
x86_isa_irq_to_gsi (const x86_madt_irq_info &info, uint8_t isa_irq) noexcept;

// Resolves an ISA IRQ against the active MADT topology stored by
// x86_madt_init_irqs ().
[[nodiscard]] x86_isa_irq_route x86_lookup_isa_irq (uint8_t isa_irq) noexcept;

// Parses ACPI MADT and brings up x86 interrupt hardware: disables legacy 8259A
// PICs when PCAT_COMPAT is set, registers CPU APIC IDs, initializes LAPIC,
// registers all IOAPIC domains, applies ISA overrides, and optionally
// registers the LAPIC MSI/MSI-X domain when `msi_count > 0`.
[[nodiscard]] lx_status_t
x86_madt_init_irqs (const acpi_lite::acpi_parser_interface &parser,
                    kbl::inline_function<uintptr_t (uint64_t)> phys_to_virt,
                    bool use_x2apic, bool has_tsc_deadline,
                    uint64_t bus_freq_hz, uint32_t msi_base_irq,
                    uint32_t msi_count) noexcept;

#endif // ARCH_X86_ACPI_IRQ_H
