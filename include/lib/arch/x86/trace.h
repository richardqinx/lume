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
// Copyright 2020 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_TRACE_H
#define LIB_ARCH_X86_TRACE_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>
#include <lib/arch/x86/msr.h>

#include <ktl/optional.h>

namespace arch
{

// [intel/vol3]: 17.4.1 IA32_DEBUGCTL MSR.
// [amd/vol2]: 13.1.1.6  Debug-Control MSR (DebugCtl).
//
// Trace/Profile Resource Control.
struct debug_control_msr
    : public x86_msr_base<debug_control_msr, x86_msr::IA32_DEBUGCTL>
{
  // Bits [63:16] are reserved.
  DEF_BIT (15, rtm_debug);
  DEF_BIT (14, freeze_while_smm);
  DEF_BIT (13, enable_uncore_pmi);
  DEF_BIT (12, freeze_perfmon_on_pmi);
  DEF_BIT (11, freeze_lbr_on_pmi);
  DEF_BIT (10, bts_off_usr);
  DEF_BIT (9, bts_off_os);
  DEF_BIT (8, btint);
  DEF_BIT (7, bts);
  DEF_BIT (6, tr);
  // Bits [5:2] are reserved.
  DEF_BIT (1, btf);
  DEF_BIT (0, lbr);
};

// [intel/vol3]: 17.4.8.1  LBR Stack and Intel® 64 Processors.
//  `
// Last Branch Record format.
enum class x86_lbr_format : uint8_t
{
  VALUE_32BIT = 0b000000,
  VALUE_64BITLIP = 0b000001,
  VALUE_64BITEIP = 0b000010,
  VALUE_64BITEIPWITHFLAGS = 0b000011,
  VALUE_64BITEIPWITHFLAGSTSX = 0b000100,
  VALUE_64BITEIPWITHINFO = 0b000101,
  VALUE_64BITLIPWITHFLAGSCYCLES = 0b000110,
  VALUE_64BITLIPWITHINFO = 0b000111,
};

// [intel/vol3]; 18.6.2.4.2  PEBS Record Format.
//
// PEBS record format.
enum class x86_pebs_format : uint8_t
{
  VALUE_0000B = 0b0000,
  VALUE_0001B = 0b0001,
  VALUE_0010B = 0b0010,
  VALUE_0011B = 0b0011,
  VALUE_0100B = 0b0100,
};

// [intel/vol3]: Figure 18-63.  Layout of IA32_PERF_CAPABILITIES MSR.
//
// Enumerates the existence of performance monitoring features.
struct perf_capabilities_msr
    : public x86_msr_base<perf_capabilities_msr,
                          x86_msr::IA32_PERF_CAPABILITIES>
{
  // Bits [63: 17] are reserved.
  DEF_BIT (16, pebs_output_pt_avail);
  DEF_BIT (15, perf_metrics_available);
  // Bit 14 is reserved.
  DEF_BIT (13, fw_write);
  DEF_BIT (12, smm_freeze);
  DEF_ENUM_FIELD (x86_pebs_format, 11, 8, pebs_rec_fmt);
  DEF_BIT (7, pebs_arch_reg);
  DEF_BIT (6, pebs_trap);
  DEF_ENUM_FIELD (x86_lbr_format, 5, 0, lbr_fmt);

  template <typename CpuidIoProvider>
  static bool
  is_supported (CpuidIoProvider &&cpuid_arg)
  {
    auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
    return cpuid.template read<cpuid_feature_flags_c> ().pdcm ();
  }
};

} // namespace arch

#endif // LIB_ARCH_X86_TRACE_H
