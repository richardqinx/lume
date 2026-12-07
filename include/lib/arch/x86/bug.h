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

#ifndef LIB_ARCH_X86_BUG_H
#define LIB_ARCH_X86_BUG_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>
#include <lib/arch/x86/extension.h>
#include <lib/arch/x86/feature.h>
#include <lib/arch/x86/speculation.h>

// This file contains utilities related to probing and mitigating architectural
// bugs and vulnerabilities.
//
// In general, we cannot rely on the official means of enumerating whether a
// vulnerability is present. For example, it might only be enumerable after
// certain microcode updates are performed. Accordingly, if we cannot get an
// definitive "is not vulnerable" from the official means, we fall back to
// pessimistically assigning vulnerability on the basis of microarchitecture,
// making implicit reference to the following documents:
//
// * Intel:
//   https://software.intel.com/security-software-guidance/processors-affected-transient-execution-attack-mitigation-product-cpu-model
//   Discontinued models (e.g., Core 2, Nehalem, and Westmere) are not present
//   in the table; in those cases, we assume vulnerability by default, unless
//   otherwise mentions.
//
// * AMD: https://www.amd.com/en/corporate/product-security
//
// Further pessimistically, we default to assigning vulnerability in the case
// unknown architectures.
//
// For non-architectural MSRs whose fields give workarounds to a specific
// erratum, if no further qualification is given (e.g., a field name/mnemonic),
// we name the field "erratum_${ID}_workaround".

namespace arch
{

namespace internal
{

// A trivial MSR I/O provider that can be used in instances in which we do not
// wish MSR writes to take effect but still wish to observe the result (e.g., a
// dry-run context of sorts).
struct null_msr_io
{
  template <typename IntType>
  void
  write (IntType, uint32_t) const
  {
  }

  template <typename IntType>
  IntType
  read (uint32_t) const
  {
    return 0;
  }
};

} // namespace internal

// [amd/ssbd] references bits 10, 33, 54.
// [amd/rg/17h/00h-0Fh] references bits 4, 57.
//
// MSRC001_1020.
struct amd_load_store_configuration_msr
    : public x86_msr_base<amd_load_store_configuration_msr,
                          x86_msr::MSRC001_1020>
{
  // Bits [63:58] are reserved/unknown.
  DEF_BIT (57, erratum_1095_workaround);
  // Bits [56:55] are reserved/unknown.
  DEF_BIT (54, ssbd_15h);
  // Bits [53:34] are reserved/unknown.
  DEF_BIT (33, ssbd_16h);
  // Bits [32:11] are reserved/unknown.
  DEF_BIT (10, ssbd_17h);
  // Bits [9:5] are reserved/unknown.
  DEF_BIT (4, erratum_1033_workaround);
  // Bits [3:0] are reserved/unknown.
};

// [amd/rg/17h/00h-0Fh] references bit 4.
//
// MSRC001_1028.
struct amd_c0011028_msr
    : public x86_msr_base<amd_c0011028_msr, x86_msr::MSRC001_1028>
{
  // Bits [63:5] are reserved/unknown.
  DEF_BIT (4, erratum_1049_workaround);
  // Bits [3:0] are reserved/unknown.
};

// [amd/rg/17h/00h-0Fh] references bit 13.
//
// MSRC001_1029.
struct amd_c0011029_msr
    : public x86_msr_base<amd_c0011029_msr, x86_msr::MSRC001_1029>
{
  // Bits [63:14] are reserved/unknown.
  DEF_BIT (13, erratum_1021_workaround);
  // Bits [12:0] are reserved/unknown.
};

// [amd/rg/17h/00h-0Fh] references bit 34.
//
// MSRC001_102D.
struct amd_c001102d_msr
    : public x86_msr_base<amd_c001102d_msr, x86_msr::MSRC001_102D>
{
  // Bits [63:35] are reserved/unknown.
  DEF_BIT (34, erratum_1091_workaround);
  // Bits [33:0] are reserved/unknown.
};

// Whether the CPU is susceptible to swapgs speculation attacks:
// https://software.intel.com/security-software-guidance/advisory-guidance/speculative-behavior-swapgs-and-segment-registers
//
// CVE-2019-1125.
template <typename CpuidIoProvider>
inline bool
has_x86_swapgs_bug (CpuidIoProvider &&cpuid_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  switch (arch::get_vendor (cpuid))
    {
    case arch::vendor::UNKNOWN:
    // All Intel CPUs seem to be affected and there is no indication that they
    // intend to fix this.
    case arch::vendor::INTEL:
      return true;
    case arch::vendor::AMD:
      return false;
    }
  return false;
}

// Whether the CPU is susceptible to any of the Microarchitectural Data
// Sampling (MDS) bugs.
//
// CVE-2018-12126, CVE-2018-12127, CVE-2018-12130, CVE-2019-11091.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_x86_mds_bugs (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // https://software.intel.com/security-software-guidance/resources/processors-affected-microarchitectural-data-sampling
  if (arch_capabilities_msr::is_supported (cpuid)
      && arch_capabilities_msr::get ().read_from (&msr).mds_no ())
    {
      return false;
    }

  switch (get_microarchitecture (cpuid))
    {
    case microarchitecture::UNKNOWN:
    case microarchitecture::INTEL_CORE2:
    case microarchitecture::INTEL_NEHALEM:
    case microarchitecture::INTEL_WESTMERE:
    case microarchitecture::INTEL_SANDY_BRIDGE:
    case microarchitecture::INTEL_IVY_BRIDGE:
    case microarchitecture::INTEL_HASWELL:
    case microarchitecture::INTEL_BROADWELL:
    case microarchitecture::INTEL_SKYLAKE:
    case microarchitecture::INTEL_SKYLAKE_SERVER:
    case microarchitecture::INTEL_CANNON_LAKE:
    case microarchitecture::INTEL_ICE_LAKE:
    case microarchitecture::INTEL_SILVERMONT:
    case microarchitecture::INTEL_AIRMONT:
      return true;
    case microarchitecture::INTEL_TIGER_LAKE:
    case microarchitecture::INTEL_ALDER_LAKE:
    case microarchitecture::INTEL_RAPTOR_LAKE:
    case microarchitecture::INTEL_BONNELL:
    case microarchitecture::INTEL_SALTWELL:
    case microarchitecture::INTEL_GOLDMONT:
    case microarchitecture::INTEL_GOLDMONT_PLUS:
    case microarchitecture::INTEL_TREMONT:
    case microarchitecture::AMD_FAMILY_BULLDOZER:
    case microarchitecture::AMD_FAMILY_JAGUAR:
    case microarchitecture::AMD_FAMILY_ZEN:
    case microarchitecture::AMD_FAMILY_ZEN3:
      return false;
    }
  return true;
}

// Whether the CPU is susceptible to the TSX Asynchronous Abort (TAA) bug.
//
// CVE-2019-11135.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_x86_taa_bug (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // https://software.intel.com/security-software-guidance/advisory-guidance/intel-transactional-synchronization-extensions-intel-tsx-asynchronous-abort
  //
  // A processor is affected by TAA if both of the following are true:
  // * CPU supports TSX (indicated by the HLE or RTM features);
  // * CPU does not enumerate TAA_NO.
  const bool taa_no
      = arch_capabilities_msr::is_supported (cpuid)
        && arch_capabilities_msr::get ().read_from (&msr).taa_no ();
  if (!tsx_is_supported (cpuid) || taa_no)
    {
      return false;
    }
  switch (get_microarchitecture (cpuid))
    {
    case microarchitecture::UNKNOWN:
    case microarchitecture::INTEL_HASWELL:
    case microarchitecture::INTEL_BROADWELL:
    case microarchitecture::INTEL_SKYLAKE:
    case microarchitecture::INTEL_SKYLAKE_SERVER:
    case microarchitecture::INTEL_CANNON_LAKE:
    case microarchitecture::INTEL_ICE_LAKE:
      return true;
    case microarchitecture::INTEL_CORE2:    // Does not implement TSX.
    case microarchitecture::INTEL_NEHALEM:  // Does not implement TSX.
    case microarchitecture::INTEL_WESTMERE: // Does not implement TSX.
    case microarchitecture::INTEL_SANDY_BRIDGE:
    case microarchitecture::INTEL_IVY_BRIDGE:
    case microarchitecture::INTEL_TIGER_LAKE:
    case microarchitecture::INTEL_ALDER_LAKE:
    case microarchitecture::INTEL_RAPTOR_LAKE:
    case microarchitecture::INTEL_BONNELL:
    case microarchitecture::INTEL_SALTWELL:
    case microarchitecture::INTEL_SILVERMONT:
    case microarchitecture::INTEL_AIRMONT:
    case microarchitecture::INTEL_GOLDMONT:
    case microarchitecture::INTEL_GOLDMONT_PLUS:
    case microarchitecture::INTEL_TREMONT:
    case microarchitecture::AMD_FAMILY_BULLDOZER:
    case microarchitecture::AMD_FAMILY_JAGUAR:
    case microarchitecture::AMD_FAMILY_ZEN:
    case microarchitecture::AMD_FAMILY_ZEN3:
      return false;
    }
  return true;
}

// Whether the CPU is susceptible to any of the MDS or TAA bugs, which are
// closely related and similarly mitigated.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_x86_mds_taa_bugs (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  return has_x86_mds_bugs (cpuid, msr) || has_x86_taa_bug (cpuid, msr);
}

// Whether the MDS/TAA bugs can be mitigated, which all make use of the same
// method (MD_CLEAR):
// https://software.intel.com/security-software-guidance/deep-dives/deep-dive-intel-analysis-microarchitectural-data-sampling#mitigation4processors
template <typename CpuidIoProvider>
inline bool
can_mitigate_x86_mds_taa_bugs (CpuidIoProvider &&cpuid_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  return cpuid.template read<cpuid_extended_feature_flags_d> ().md_clear ();
}

// Whether the CPU is susceptible to the Speculative Store Bypass (SSB) bug:
// https://software.intel.com/security-software-guidance/advisory-guidance/speculative-store-bypass
//
// CVE-2018-3639.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_x86_ssb_bug (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // Check if the processor explicitly advertises that it is not affected, in
  // both the Intel and AMD ways.
  if (arch_capabilities_msr::is_supported (cpuid)
      && arch_capabilities_msr::get ().read_from (&msr).ssb_no ())
    {
      return false;
    }
  if (cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid)
      && cpuid.template read<cpuid_extended_amd_feature_flags_b> ().ssb_no ())
    {
      return false;
    }
  switch (get_microarchitecture (cpuid))
    {
    case microarchitecture::UNKNOWN:
    case microarchitecture::INTEL_CORE2:
    case microarchitecture::INTEL_NEHALEM:
    case microarchitecture::INTEL_WESTMERE:
    case microarchitecture::INTEL_SANDY_BRIDGE:
    case microarchitecture::INTEL_IVY_BRIDGE:
    case microarchitecture::INTEL_HASWELL:
    case microarchitecture::INTEL_BROADWELL:
    case microarchitecture::INTEL_SKYLAKE:
    case microarchitecture::INTEL_SKYLAKE_SERVER:
    case microarchitecture::INTEL_CANNON_LAKE:
    case microarchitecture::INTEL_ICE_LAKE:
    case microarchitecture::INTEL_TIGER_LAKE:
    case microarchitecture::INTEL_ALDER_LAKE:
    case microarchitecture::INTEL_RAPTOR_LAKE:
    case microarchitecture::INTEL_GOLDMONT:
    case microarchitecture::INTEL_GOLDMONT_PLUS:
    case microarchitecture::INTEL_TREMONT:
    case microarchitecture::AMD_FAMILY_BULLDOZER:
    case microarchitecture::AMD_FAMILY_JAGUAR:
    case microarchitecture::AMD_FAMILY_ZEN:
    case microarchitecture::AMD_FAMILY_ZEN3:
      return true;
    case microarchitecture::INTEL_BONNELL:
    case microarchitecture::INTEL_SALTWELL:
    case microarchitecture::INTEL_SILVERMONT:
    case microarchitecture::INTEL_AIRMONT:
      break;
    }
  return false;
}

// Attempt to mitigate the SSB bug. Return true if the bug was successfully
// mitigated.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
mitigate_x86_ssb_bug (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  if (cpuid.template read<cpuid_extended_feature_flags_d> ().ssbd ())
    {
      LX_DEBUG_ASSERT (speculation_control_msr::is_supported (cpuid));
      speculation_control_msr::get ().read_from (&msr).set_ssbd (1).write_to (
          &msr);
      return true;
    }

  if (cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid))
    {
      const auto amd_features
          = cpuid.template read<cpuid_extended_amd_feature_flags_b> ();
      if (amd_features.ssbd ())
        {
          LX_DEBUG_ASSERT (speculation_control_msr::is_supported (cpuid));
          speculation_control_msr::get ()
              .read_from (&msr)
              .set_ssbd (1)
              .write_to (&msr);
          return true;
        }

      if (amd_features.virt_ssbd ())
        {
          LX_DEBUG_ASSERT (
              amd_virtual_speculation_control_msr::is_supported (cpuid));
          amd_virtual_speculation_control_msr::get ()
              .read_from (&msr)
              .set_ssbd (1)
              .write_to (&msr);
          return true;
        }
    }

  // [amd/ssbd]: NON-ARCHITECTURAL MSRS.
  //
  // There are non-architectural mechanisms to disable SSB for AMD families
  // 0x15-0x17.
  switch (get_microarchitecture (cpuid))
    {
    case arch::microarchitecture::AMD_FAMILY_BULLDOZER:
      amd_load_store_configuration_msr::get ()
          .read_from (&msr)
          .set_ssbd_15h (1)
          .write_to (&msr);
      return true;
    case arch::microarchitecture::AMD_FAMILY_JAGUAR:
      amd_load_store_configuration_msr::get ()
          .read_from (&msr)
          .set_ssbd_16h (1)
          .write_to (&msr);
      return true;
    case arch::microarchitecture::AMD_FAMILY_ZEN:
      amd_load_store_configuration_msr::get ()
          .read_from (&msr)
          .set_ssbd_17h (1)
          .write_to (&msr);
      return true;
    default:
      break;
    }

  return false;
}

template <typename CpuidIoProvider>
inline bool
can_mitigate_x86_ssb_bug (CpuidIoProvider &&cpuid_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  // With a null I/O provider, we can make the requisite checks without
  // actually committing the writes.
  return mitigate_x86_ssb_bug (cpuid, internal::null_msr_io{});
}

// Whether the CPU is susceptible to the Rogue Data Cache load (Meltdown) bug:
// https://software.intel.com/security-software-guidance/advisory-guidance/rogue-data-cache-load.
//
// CVE-2017-5754.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_x86_meltdown_bug (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // Check if the processor explicitly advertises that it is not affected.
  if (arch_capabilities_msr::is_supported (cpuid)
      && arch_capabilities_msr::get ().read_from (&msr).rdcl_no ())
    {
      return false;
    }
  switch (get_microarchitecture (cpuid))
    {
    case microarchitecture::UNKNOWN:
    case microarchitecture::INTEL_CORE2:
    case microarchitecture::INTEL_NEHALEM:
    case microarchitecture::INTEL_WESTMERE:
    case microarchitecture::INTEL_SANDY_BRIDGE:
    case microarchitecture::INTEL_IVY_BRIDGE:
    case microarchitecture::INTEL_HASWELL:
    case microarchitecture::INTEL_BROADWELL:
    case microarchitecture::INTEL_SKYLAKE:
    case microarchitecture::INTEL_CANNON_LAKE:
      return true;
    case microarchitecture::INTEL_ICE_LAKE:
    case microarchitecture::INTEL_TIGER_LAKE:
    case microarchitecture::INTEL_ALDER_LAKE:
    case microarchitecture::INTEL_RAPTOR_LAKE:
    case microarchitecture::INTEL_BONNELL:
    case microarchitecture::INTEL_SALTWELL:
    case microarchitecture::INTEL_SILVERMONT:
    case microarchitecture::INTEL_AIRMONT:
    case microarchitecture::INTEL_GOLDMONT:
    case microarchitecture::INTEL_TREMONT:
    case microarchitecture::AMD_FAMILY_BULLDOZER:
    case microarchitecture::AMD_FAMILY_JAGUAR:
    case microarchitecture::AMD_FAMILY_ZEN:
    case microarchitecture::AMD_FAMILY_ZEN3:
      break;
    // Special cases from the above table.
    case microarchitecture::INTEL_SKYLAKE_SERVER:
      {
        const auto info = cpuid.template read<cpuid_version_info> ();
        if (info.stepping () >= 0x6)
          { // Cascade Lake server+
            return false;
          }
        return true; // Skylake server
        break;
      }
    case microarchitecture::INTEL_GOLDMONT_PLUS:
      {
        const auto info = cpuid.template read<cpuid_version_info> ();
        if (info.stepping () == 0x1)
          { // First stepping was suceptable to Meltdown.
            return true;
          }
        break;
      }
    }
  return false;
}

// Whether the CPU is susceptible to the L1 Terminal Fault (L1TF) bug:
// https://software.intel.com/security-software-guidance/advisory-guidance/l1-terminal-fault.
//
// CVE-2018-3615, CVE-2018-3620, CVE-2018-3646.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline bool
has_x86_l1tf_bug (CpuidIoProvider &&cpuid_arg, MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  // Advertisement of RDCL_NO also implies non-susceptibility to L1TF:
  // https://software.intel.com/security-software-guidance/deep-dives/deep-dive-intel-analysis-l1-terminal-fault.
  if (arch_capabilities_msr::is_supported (cpuid)
      && arch_capabilities_msr::get ().read_from (&msr).rdcl_no ())
    {
      return false;
    }

  switch (get_microarchitecture (cpuid))
    {
    case microarchitecture::UNKNOWN:
    case microarchitecture::INTEL_CORE2:
    case microarchitecture::INTEL_NEHALEM:
    case microarchitecture::INTEL_WESTMERE:
    case microarchitecture::INTEL_SANDY_BRIDGE:
    case microarchitecture::INTEL_IVY_BRIDGE:
    case microarchitecture::INTEL_HASWELL:
    case microarchitecture::INTEL_BROADWELL:
    case microarchitecture::INTEL_SKYLAKE:
    case microarchitecture::INTEL_CANNON_LAKE:
      return true;
    case microarchitecture::INTEL_ICE_LAKE:
    case microarchitecture::INTEL_TIGER_LAKE:
    case microarchitecture::INTEL_ALDER_LAKE:
    case microarchitecture::INTEL_RAPTOR_LAKE:
    case microarchitecture::INTEL_BONNELL:
    case microarchitecture::INTEL_SALTWELL:
    case microarchitecture::INTEL_SILVERMONT:
    case microarchitecture::INTEL_AIRMONT:
    case microarchitecture::INTEL_GOLDMONT:
    case microarchitecture::INTEL_GOLDMONT_PLUS:
    case microarchitecture::INTEL_TREMONT:
    case microarchitecture::AMD_FAMILY_BULLDOZER:
    case microarchitecture::AMD_FAMILY_JAGUAR:
    case microarchitecture::AMD_FAMILY_ZEN:
    case microarchitecture::AMD_FAMILY_ZEN3:
      break;
    // Special cases from the above table.
    case microarchitecture::INTEL_SKYLAKE_SERVER:
      {
        const auto info = cpuid.template read<cpuid_version_info> ();
        if (info.stepping () >= 0x6)
          { // Cascade Lake server+
            return false;
          }
        return true; // Skylake server
        break;
      }
    }
  return false;
}

// An architecturally prescribed mitigation for Spectre v2.
enum class spectre_v2_mitigation
{
  // Enhanced/always-on IBRS (i.e., IBRS that can be enabled once without
  // automatic disabling) is preferred alone.
  IBRS,

  // IBPB and/or retpoline are recommended.
  IBPB_RETPOLINE,

  // IBPB and/or retpoline are recommended - and STIPB, though not preferred as
  // a performant mitigation, is also present and may be used.
  IBPB_RETPOLINE_STIBP,
};

// Returns the preferred Spectre v2 mitigation strategy.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline spectre_v2_mitigation
get_preferred_spectre_v2_mitigation (CpuidIoProvider &&cpuid_arg,
                                     MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  switch (get_vendor (cpuid))
    {
    case vendor::UNKNOWN:
    case vendor::INTEL:
      // https://software.intel.com/security-software-guidance/advisory-guidance/branch-target-injection
      //
      // If enhanced IBRS are supported, it should be used for mitigation
      // instead of retpoline; else retpoline
      if (has_ibrs (cpuid, msr, /*always_on_mode=*/true))
        {
          return spectre_v2_mitigation::IBRS;
        }
      break;
    case vendor::AMD:
      {
        // [amd/ibc]: EXTENDED USAGE MODELS.
        // AMD further offers a feature bit to indicate whether IBRS is a
        // preffered mitigation strategy.
        if (has_ibrs (cpuid, msr, /*always_on_mode=*/true)
            && cpuid_supports<cpuid_extended_amd_feature_flags_b> (cpuid)
            && cpuid.template read<cpuid_extended_amd_feature_flags_b> ()
                   .prefers_ibrs ())
          {
            return spectre_v2_mitigation::IBRS;
          }
        // [amd/ibc]: USAGE.
        // Though not recommended, STIPB is still a viable mitigation strategy.
        if (has_stibp (cpuid, /*always_on_mode=*/true))
          {
            return spectre_v2_mitigation::IBPB_RETPOLINE_STIBP;
          }
        break;
      }
    }

  // Retpolines comprise an architecturally agnostic, pure software solution,
  // which makes it a sensible default strategy.
  return spectre_v2_mitigation::IBPB_RETPOLINE;
}

// Applies workarounds to processor-specific errata.
template <typename CpuidIoProvider, typename MsrIoProvider>
inline void
apply_x86_errata_workarounds (CpuidIoProvider &&cpuid_arg,
                              MsrIoProvider &&msr_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  auto &&msr = ktl::forward<MsrIoProvider> (msr_arg);
  if (cpuid.template read<cpuid_feature_flags_c> ().hypervisor ())
    {
      return;
    }

  switch (arch::get_vendor (cpuid))
    {
    case vendor::UNKNOWN:
    case vendor::INTEL:
      break;
    case vendor::AMD:
      {
        const auto info = cpuid.template read<cpuid_version_info> ();
        switch (info.family ())
          {
          case 0x17:
            {
              switch (info.model ())
                {
                // [amd/rg/17h/00h-0Fh].
                case 0x00 ... 0x0f:
                  {
                    // ZP-B1 refers to (model, stepping) == (1, 1); some of the errata
                    // are detailed as only applying to that CPU.
                    const bool zp_b1
                        = info.model () == 1 && info.stepping () == 1;

                    // 1021: Load Operation May Receive Stale Data From Older Store Operation.
                    amd_c0011029_msr::get ()
                        .read_from (&msr)
                        .set_erratum_1021_workaround (1)
                        .write_to (&msr);

                    auto lscfg
                        = amd_load_store_configuration_msr::get ().read_from (
                            &msr);
                    // 1033: A Lock Operation May Cause the System to Hang.
                    if (zp_b1)
                      {
                        lscfg.set_erratum_1033_workaround (1);
                      }
                    // 1095: Potential Violation of Read Ordering In Lock Operation in SMT Mode.
                    if (true)
                      { // TODO(https://fxbug.dev/42113091): Do not apply if SMT is disabled.
                        lscfg.set_erratum_1095_workaround (1);
                      }
                    lscfg.write_to (&msr);

                    // 1049: FCMOV Instruction May Not Execute Correctly.
                    amd_c0011028_msr::get ()
                        .read_from (&msr)
                        .set_erratum_1049_workaround (1)
                        .write_to (&msr);

                    // 1091: 4K Address Boundary Crossing Load Operation May Receive Stale Data.
                    amd_c001102d_msr::get ()
                        .read_from (&msr)
                        .set_erratum_1091_workaround (1)
                        .write_to (&msr);
                    break;
                  }
                }
              break;
            }
          }
        break;
      }
    }
}

} // namespace arch

#endif // LIB_ARCH_X86_BUG_H
