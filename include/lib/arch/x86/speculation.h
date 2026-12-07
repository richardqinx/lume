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

#ifndef LIB_ARCH_X86_SPECULATION_H
#define LIB_ARCH_X86_SPECULATION_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>
#include <lib/arch/x86/feature.h>
#include <lib/arch/x86/msr.h>
#include <lume/assert.h>

namespace arch
{

// [intel/vol4]: Table 2-2.  IA-32 Architectural MSRs (Contd.).
// [amd/ibc]: PRESENCE.
// [amd/ssbd]: PRESENCE.
//
// IA32_SPEC_CTRL.
//
// Speculation control.
struct speculation_control_msr
    : public x86_msr_base<speculation_control_msr, x86_msr::IA32_SPEC_CTRL>
{
  // Bits [63:3] are reserved.
  DEF_BIT (2, ssbd);
  DEF_BIT (1, stibp);
  DEF_BIT (0, ibrs);

  template <typename CpuidIoProvider>
  static bool
  is_supported (CpuidIoProvider &&cpuid_arg)
  {
    auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
    // Intel documents that the MSR is supported only if one of the kinds of
    // speculation it can control is itself enumerated; AMD does similarly, but
    // that information must be cobbled together from [amd/ibc] and [amd/ssbd].

    // The Intel way:
    const auto intel_features
        = cpuid.template read<cpuid_extended_feature_flags_d> ();
    if (intel_features.ibrs_ibpb () || intel_features.stibp ()
        || intel_features.ssbd ())
      {
        return true;
      }

    // The AMD way:
    if (!cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid))
      {
        return false;
      }
    const auto amd_features
        = cpuid.template read<cpuid_extended_amd_feature_flags_b> ();
    return amd_features.ibrs () || amd_features.stibp ()
           || amd_features.ssbd ();
  }
};

// [amd/ssbd]: PRESENCE.
//
// MSR_VIRT_SPEC_CTRL.
//
// Virtual speculation control (e.g., for hypervisor usage).
struct amd_virtual_speculation_control_msr
    : public x86_msr_base<amd_virtual_speculation_control_msr,
                          x86_msr::MSR_VIRT_SPEC_CTRL>
{
  // Bits [63:3] are reserved.
  DEF_BIT (2, ssbd);
  // Bits [1:0] are reserved.

  template <typename CpuidIoProvider>
  static bool
  is_supported (CpuidIoProvider &&cpuid_arg)
  {
    auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
    // [amd/ssbd]: HYPERVISOR USAGE MODELS.
    return cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid)
           && cpuid.template read<cpuid_extended_amd_feature_flags_b> ()
                  .virt_ssbd ();
  }
};

// [intel/vol4]: Table 2-2.  IA-32 Architectural MSRs (Contd.).
// [amd/ibc]: PRESENCE.
//
// IA32_PRED_CMD.
//
// Prediction command control (write-only).
struct prediction_command_msr
    : public x86_msr_base<prediction_command_msr, x86_msr::IA32_PRED_CMD>
{
  // Bits [63:1] are reserved.
  DEF_BIT (0, ibpb);

  // This MSR is supported if any of its corresponding features are in turn
  // supported.
  template <typename CpuidIoProvider>
  static bool
  is_supported (CpuidIoProvider &&cpuid_arg)
  {
    auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
    return has_ibpb (cpuid);
  }
};

// Whether the Indirect Branch Prediction Barrier (IBPB) is supported.
//
// https://software.intel.com/security-software-guidance/deep-dives/deep-dive-indirect-branch-predictor-barrier.
template <typename CpuidIoProvider>
inline bool
has_ibpb (CpuidIoProvider &&cpuid_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  // The Intel way.
  if (cpuid_supports<cpuid_extended_feature_flags_d> (cpuid)
      && cpuid.template read<cpuid_extended_feature_flags_d> ().ibrs_ibpb ())
    {
      return true;
    }

  // [amd/ibc]: PRESENCE.
  // The AMD way.
  return cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid)
         && cpuid.template read<cpuid_extended_amd_feature_flags_b> ().ibpb ();
}

// Issues an IBPB (Indirect Branch Prediction Barrier), which requires the
// feature to be supported.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline void
issue_ibpb (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  LX_DEBUG_ASSERT (arch::prediction_command_msr::is_supported (cpuid));
  arch::prediction_command_msr::get ().from_value (0).set_ibpb (1).write_to (
      &msr);
}

// Whether Indirect Branch Restricted Speculation (IBRS) is supported. The
// "always on" mode refers to an optimization in which IBRS need only be
// enabled once; IBRS in this mode are also referred to as "enhanced".
//
// https://software.intel.com/security-software-guidance/deep-dives/deep-dive-indirect-branch-restricted-speculation.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_ibrs (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg,
          bool always_on_mode)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // The Intel way.
  const bool intel_always_on
      = arch_capabilities_msr::is_supported (cpuid)
        && arch_capabilities_msr::get ().read_from (&msr).ibrs_all ();
  const bool intel_present
      = cpuid.template read<cpuid_extended_feature_flags_d> ().ibrs_ibpb ();
  if (intel_present && (!always_on_mode || intel_always_on))
    {
      return true;
    }

  // The AMD way.
  if (cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid))
    {
      const auto features
          = cpuid.template read<cpuid_extended_amd_feature_flags_b> ();
      if (features.ibrs () && (!always_on_mode || features.ibrs_always_on ()))
        {
          return true;
        }
    }

  return false;
}

// Enables IBRS, which requires the feature to be supported.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline void
enable_ibrs (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  LX_DEBUG_ASSERT (speculation_control_msr::is_supported (cpuid));
  speculation_control_msr::get ().read_from (&msr).set_ibrs (1).write_to (
      &msr);
}

// Whether Single Thread Indirect Branch Predictors (STIBP) are supported. The
// "always on" mode refers to an optimization in which STIBP need only be
// enabled once.
//
// https://software.intel.com/security-software-guidance/deep-dives/deep-dive-single-thread-indirect-branch-predictors.
template <typename CpuidIoProvider>
inline bool
has_stibp (CpuidIoProvider &&cpuid_arg, bool always_on_mode)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  // The Intel way.
  const bool intel_present
      = cpuid.template read<cpuid_extended_feature_flags_d> ().stibp ();
  if (intel_present && !always_on_mode)
    { // Intel does not offer an "always on" mode.
      return true;
    }

  // The AMD way.
  if (cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid))
    {
      const auto features
          = cpuid.template read<cpuid_extended_amd_feature_flags_b> ();
      if (features.stibp ()
          && (!always_on_mode || features.stibp_always_on ()))
        {
          return true;
        }
    }
  return false;
}

// Enables STIBP, which requires the feature to be supported.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline void
enable_stibp (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  LX_DEBUG_ASSERT (speculation_control_msr::is_supported (cpuid));
  speculation_control_msr::get ().read_from (&msr).set_stibp (1).write_to (
      &msr);
}

} // namespace arch

#endif // LIB_ARCH_X86_SPECULATION_H
