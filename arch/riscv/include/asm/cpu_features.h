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
// RISC-V CPU capability enumeration, ISA parser, and vendor identification.

#ifndef ARCH_RISCV_ASM_CPU_FEATURES_H
#define ARCH_RISCV_ASM_CPU_FEATURES_H

#include <ktl/string_view.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/cpu.h>

// Curated set of RISC-V extensions relevant to the Lume kernel.
enum class riscv_feature : uint32_t
{
  // Single-letter base and standard extensions.
  I = 0,
  M,
  A,
  F,
  D,
  C,
  B,
  V,
  H,

  // Unprivileged multi-letter extensions.
  ZICSR,
  ZIFENCEI,
  ZICNTR,
  ZIHPM,
  ZICBOM,
  ZICBOZ,
  ZBA,
  ZBB,
  ZBS,

  // Supervisor multi-letter extensions.
  SVPBMT,
  SVNAPOT,
  SVINVAL,
  SSTC,
  SSCOFPMF,

  MAX,
};

using riscv_feature_set = cpu_feature_set<riscv_feature>;

struct riscv_cpu_caps
{
  riscv_feature_set features{};
  uint32_t cbom_block_size = 0;
  uint32_t cboz_block_size = 0;
  uint64_t vlenb = 0;
  uint64_t mvendorid = 0;
  uint64_t marchid = 0;
  uint64_t mimpid = 0;
};

// Parse a standard devicetree `riscv,isa` string (for example
// "rv64imafdc_zicbom_svpbmt_sstc" or "rv64i2p1_m2p0_a2p1_c2p0") into a
// riscv_feature_set.
[[nodiscard]] riscv_feature_set
riscv_parse_isa_string (ktl::string_view isa) noexcept;

// Look up human-readable vendor / microarchitecture strings from SBI
// mvendorid / marchid values (returns nullptr if unknown).
[[nodiscard]] const char *riscv_vendor_name (uint64_t mvendorid) noexcept;
[[nodiscard]] const char *riscv_arch_name (uint64_t mvendorid,
                                           uint64_t marchid) noexcept;

// Aggregate per-hart capabilities into the system-wide common capability set
// (features are intersected across all reported harts).
void riscv_cpu_caps_reset () noexcept;
void riscv_cpu_caps_add_hart (const riscv_cpu_caps &hart_caps) noexcept;

[[nodiscard]] const riscv_cpu_caps &riscv_system_caps () noexcept;
[[nodiscard]] bool riscv_has_feature (riscv_feature feature) noexcept;

#endif // ARCH_RISCV_ASM_CPU_FEATURES_H
