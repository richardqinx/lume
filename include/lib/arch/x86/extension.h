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
// Copyright 2021 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_EXTENSION_H
#define LIB_ARCH_X86_EXTENSION_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>
#include <lib/arch/x86/feature.h>
#include <lib/arch/x86/msr.h>

namespace arch
{

// [intel/vol4]: Table 2-2.  IA-32 Architectural MSRs (Contd.).
//
// IA32_TSX_CTRL.
//
// TSX (Transactional Synchronization Extension) controls.
struct tsx_control_msr
    : public x86_msr_base<tsx_control_msr, x86_msr::IA32_TSX_CTRL>
{
  // Bits [63:2] are reserved.
  DEF_BIT (1, rtm_disable);
  DEF_BIT (0, tsx_cpuid_clear);

  template <typename CpuidIoProvider, typename MsrIoProvider>
  static bool
  is_supported (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
  {
    auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
    auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
    return arch_capabilities_msr::is_supported (cpuid)
           && arch_capabilities_msr::get ().read_from (&msr).tsx_ctrl ();
  }
};

template <typename CpuidIoProvider>
inline bool
tsx_is_supported (CpuidIoProvider &&cpuid_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  // [intel/vol3]: 18.3.6.5     Performance Monitoring and Intel® TSX.
  const auto features = cpuid.template read<cpuid_extended_feature_flags_b> ();
  return features.hle () || features.rtm ();
}

// Attempts to disable TSX and returns whether it was successful.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
disable_tsx (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  if (!tsx_control_msr::is_supported (cpuid, msr))
    {
      return false;
    }
  tsx_control_msr::get ()
      .read_from (&msr)
      .set_rtm_disable (1)
      .set_tsx_cpuid_clear (1)
      .write_to (&msr);
  return true;
}

} // namespace arch

#endif // LIB_ARCH_X86_EXTENSION_H
