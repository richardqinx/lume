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

#ifndef LIB_ARCH_X86_POWER_H
#define LIB_ARCH_X86_POWER_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>
#include <lib/arch/x86/feature.h>

namespace arch
{

// Sets the "Turbo" state, which allows the processor to dynamically adjust and
// control its operating frequency. Turbo here collectively refers to the
// analogous technologies of "Intel Turbo Boost" and "AMD Turbo Core". Returns
// false if Turbo is unsupported; else returns true.
//
// For more detail, see:
// [intel/vol3]: 14.3.3  Intel® Turbo Boost Technology.
// [amd/vol2]: 17.2  Core Performance Boost.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
set_x86_cpu_turbo_state (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg,
                         bool enable)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // [intel/vol3]: 14.3.2.1  Discover Hardware Support and Enabling of Opportunistic Processor
  // Performance Operation.
  //
  // The Intel way, which Intel makes rather convoluted. Initially, when
  // powered on, IA32_MISC_ENABLE enumerates whether Turbo is supported: if
  // IDA_DISABLE is set, then Turbo is supported and is disabled by default;
  // else it is not supported. Moreover, unlike every other CPUID feature, leaf
  // 0x6 EAX does not enumerate whether Turbo is supported, but instead
  // dynamically reflects the actual Turbo state. Accordingly, to determine
  // whether Turbo is supported we must cross-reference both CPUID and MSR
  // state.
  //
  // IDA stands for "Intel Dynamic Acceleration", an earlier name/iteration of
  // Intel Turbo Boost.
  if (misc_features_msr::is_supported (cpuid)
      && cpuid_supports<cpuid_thermal_and_power_feature_flags_a> (cpuid))
    {
      const auto intel_features
          = cpuid.template read<cpuid_thermal_and_power_feature_flags_a> ();
      auto misc_enable = misc_features_msr::get ().read_from (&msr);
      const bool intel_supported_and_on
          = intel_features.turbo () || intel_features.turbo_max ();
      const bool intel_supported_and_off = misc_enable.ida_disable ();
      const bool intel_supported
          = intel_supported_and_on || intel_supported_and_off;
      if (intel_supported)
        {
          misc_enable.set_ida_disable (!enable).write_to (&msr);
          return true;
        }
    }

  // The AMD way.
  // CPB stands for "Core Performance Boost", an earlier name/iteration of AMD
  // Turbo Core.
  if (cpuid_supports<cpuid_advanced_power_feature_flags> (cpuid)
      && cpuid.template read<cpuid_advanced_power_feature_flags> ().cpb ())
    {
      amd_hardware_configuration_msr::get ()
          .read_from (&msr)
          .set_cpb_dis (!enable)
          .write_to (&msr);
      return true;
    }

  // Unsupported.
  return false;
}

} // namespace arch

#endif // LIB_ARCH_X86_POWER_H
