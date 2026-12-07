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

#ifndef LIB_ARCH_X86_CPUID_H
#define LIB_ARCH_X86_CPUID_H

#include <ktl/array.h>
#include <ktl/iterator.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

#include <lume/assert.h>
#include <lib/hwreg/bitfields.h>

namespace arch
{

// An hwreg-compatible interface for reading CPUID values, where the
// "addresses" correspond to the EAX, EBX, ECX, and EDX registers. The values
// are expected to be programmatically filled before use, e.g., using
// the compiler-supplied <cpuid.h> (not included here, since it is x86-only):
// ```
// cpuid_count(leaf, subleaf, m_values[cpuid_io::EAX], m_values[cpuid_io::EBX],
//             m_values[cpuid_io::ECX], m_values[cpuid_io::EDX]);
// ```
struct cpuid_io
{
  enum reg : uint32_t
  {
    EAX = 0,
    EBX = 1,
    ECX = 2,
    EDX = 3,
  };

  // The API needs this to be a template even though only one type is valid.
  // In the general case, this is usually a template that admits multiple
  // possible integer types.  So calls to it from template-generic code use
  // `io.template read<uint32_t>(offset)` and the like, which is invalid if
  // this is not a template function.
  template <typename T>
  T
  read (uint32_t reg) const
  {
    static_assert (ktl::is_same_v<T, uint32_t>);
    LX_ASSERT (reg < ktl::size (m_values));
    return m_values[reg];
  }

  uint32_t m_values[4];
};

// Define a "CPUID value type" as any type with the following:
// * static constexpr uint32_t members, `LEAF` and `SUBLEAF` giving the
//   associated leaf and subleaf;
// * a static `get()` method returning a `hwreg::register_addr` object holding
//   an "address" of one of the `cpuid_io::reg` values.
//
// CPUID "I/O" providers will deal in such types. See arch::boot_cpuid_io and
// arch::testing::FakeCpuidIo for instances of such contracts.
//
// Note: there is no inherent relationship between the CPUID value type and the
// return type of `get()`. In practice, a CPUID value type might be precisely
// the hwreg register type expressing the bit layout or a sort of getter for
// such a type (the utility of which lies in the fact that hwreg register
// types cannot be templated, for various reasons).
//
// We use Intel's terms of "leaf" and "subleaf" over AMD's "function" and
// "subfunction" as the latter pair is more overloaded and ambiguous.

// cpuid_io_value is a convenience type for defining a CPUID value type.
template <typename value_type, uint32_t Leaf, uint32_t Subleaf,
          cpuid_io::reg OutputRegister>
struct cpuid_io_value
{
  static constexpr uint32_t LEAF = Leaf;
  static constexpr uint32_t SUBLEAF = Subleaf;

  static auto
  get ()
  {
    return hwreg::register_addr<value_type> (OutputRegister);
  }
};

// cpuid_io_value_base is a convenience type for defining both a CPUID value type
// as well as the associated register type. hwreg::enable_printer may be
// provided for generation of assembly constants representing the fields; see
// <lib/hwreg/asm.h> for more details and heed the provisos there.
template <typename value_type, uint32_t Leaf, uint32_t Subleaf,
          cpuid_io::reg OutputRegister, typename AsmGeneration = void>
struct cpuid_io_value_base
    : public hwreg::register_base<value_type, uint32_t, AsmGeneration>,
      public cpuid_io_value<value_type, Leaf, Subleaf, OutputRegister>
{
};

enum class vendor
{
  UNKNOWN,
  INTEL,
  AMD,
};

// The list is not exhaustive and is in chronological order within groupings.
// Microarchictectures that use the same processor (and, say, differ only in
// performance or SoC composition) are regarded as equivalent.
enum class microarchitecture
{
  UNKNOWN,

  // Intel Core family (64-bit, display family 0x6).
  INTEL_CORE2,
  INTEL_NEHALEM,
  INTEL_WESTMERE,
  INTEL_SANDY_BRIDGE,
  INTEL_IVY_BRIDGE,
  INTEL_HASWELL,
  INTEL_BROADWELL,
  // Includes Kaby/Coffee/Whiskey/Amber/Comet Lake.
  INTEL_SKYLAKE,
  // Includes Cascade/Cooper Lake.
  INTEL_SKYLAKE_SERVER,
  // A 10nm prototype only ever released on the Intel Core i3-8121U.
  INTEL_CANNON_LAKE,
  INTEL_ICE_LAKE,
  INTEL_TIGER_LAKE,
  INTEL_ALDER_LAKE,
  INTEL_RAPTOR_LAKE,

  // Intel Atom family.
  INTEL_BONNELL,
  INTEL_SALTWELL,
  INTEL_SILVERMONT,
  INTEL_AIRMONT,
  INTEL_GOLDMONT,
  INTEL_GOLDMONT_PLUS,
  INTEL_TREMONT,

  // AMD families.

  // Bulldozer/Piledriver/Steamroller/Excavator.
  AMD_FAMILY_BULLDOZER,
  // Jaguar.
  AMD_FAMILY_JAGUAR,
  // Zen 1, 1+, 2.
  AMD_FAMILY_ZEN,
  // Zen 3, 4.
  AMD_FAMILY_ZEN3,
};

ktl::string_view to_string (vendor vendor);
ktl::string_view to_string (microarchitecture microarch);

//---------------------------------------------------------------------------//
// Leaf/Function 0x0.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.3.1  Function 0h—Maximum Standard Function Number and Vendor String.
//---------------------------------------------------------------------------//

// [amd/vol3]: E.3.1, CPUID Fn0000_0000_EAX Largest Standard Function Number.
struct cpuid_maximum_leaf
    : public cpuid_io_value_base<cpuid_maximum_leaf, 0x0, 0x0, cpuid_io::EAX>
{
  DEF_FIELD (31, 0, leaf);
};

// [amd/vol3]: E.3.1, CPUID Fn0000_0000_E[D,C,B]X Processor Vendor.
struct cpuid_vendor_b
    : public cpuid_io_value_base<cpuid_vendor_b, 0x0, 0x0, cpuid_io::EBX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_vendor_c
    : public cpuid_io_value_base<cpuid_vendor_c, 0x0, 0x0, cpuid_io::ECX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_vendor_d
    : public cpuid_io_value_base<cpuid_vendor_d, 0x0, 0x0, cpuid_io::EDX>
{
  DEF_FIELD (31, 0, value);
};

template <typename CpuidIoProvider>
vendor
get_vendor (CpuidIoProvider &&io_arg)
{
  auto &&io = ktl::forward<CpuidIoProvider> (io_arg);

  const uint32_t ids[] = {
    io.template read<cpuid_vendor_b> ().value (),
    io.template read<cpuid_vendor_d> ().value (),
    io.template read<cpuid_vendor_c> ().value (),
  };
  ktl::string_view name{ reinterpret_cast<const char *> (ids), sizeof (ids) };
  if (name == "GenuineIntel"sv)
    {
      return vendor::INTEL;
    }
  else if (name == "AuthenticAMD"sv)
    {
      return vendor::AMD;
    }
  return vendor::UNKNOWN;
}

//---------------------------------------------------------------------------//
// Leaf/Function 0x1.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.3.2  Function 1h—Processor and Processor Feature Identifiers
//---------------------------------------------------------------------------//

// [intel/vol2]: Figure 3-6.  Version Information Returned by CPUID in EAX.
// [amd/vol3]: E.3.2, CPUID Fn0000_0001_EAX  Family, Model, Stepping Identifiers.
struct cpuid_version_info
    : public cpuid_io_value_base<cpuid_version_info, 0x1, 0x0, cpuid_io::EAX>
{
  // [intel/vol2]: Table 3-9.  Processor Type Field.
  enum class intel_processor_type : uint8_t
  {
    ORIGINAL_OEM = 0b00,
    INTEL_OVERDRIVE = 0b01,
    DUAL = 0b10,
    RESERVED = 0b11,
  };

  // Bits [31:28] are reserved.
  DEF_FIELD (27, 20, extended_family);
  DEF_FIELD (19, 16, extended_model);
  // Bits [15:14] are reserved.
  DEF_ENUM_FIELD (intel_processor_type, 13, 12,
                  intel_processor); // Reserved on AMD.
  DEF_FIELD (11, 8, base_family);
  DEF_FIELD (7, 4, base_model);
  DEF_FIELD (3, 0, stepping);

  uint8_t family () const;
  uint8_t model () const;

  // Attempts to derives the microarchitecture with the assumption that the
  // system relates to a particular vendor.
  microarchitecture get_microarchitecture (vendor vendor) const;
};

template <typename CpuidIoProvider>
microarchitecture
get_microarchitecture (CpuidIoProvider &&io)
{
  auto vendor = get_vendor (io);
  return ktl::forward<CpuidIoProvider> (io)
      .template read<cpuid_version_info> ()
      .get_microarchitecture (vendor);
}

struct cpuid_processor_info
    : public cpuid_io_value_base<cpuid_processor_info, 0x1, 0x0, cpuid_io::EBX>
{
  DEF_FIELD (31, 24, initial_apic_id);
  DEF_FIELD (23, 16, max_logical_processors);
  DEF_FIELD (15, 8, clflush_size);
  DEF_FIELD (7, 0, brand_index);

  size_t
  cache_line_size_bytes () const
  {
    return static_cast<size_t> (clflush_size ()) * 8;
  }
};

// [intel/vol2]: Table 3-10.  Feature Information Returned in the ECX Register.
// [amd/vol3]: E.3.2, CPUID Fn0000_0001_ECX Feature Identifiers.
struct cpuid_feature_flags_c
    : public cpuid_io_value_base<cpuid_feature_flags_c, 0x1, 0x0,
                                 cpuid_io::ECX, hwreg::enable_printer>
{
  // AMD documented "RAZ. Reserved for use by hypervisor to indicate guest
  // status."; Intel documents "Not Used. Always returns 0.".
  DEF_BIT (31, hypervisor);
  DEF_BIT (30, rdrand);
  DEF_BIT (29, f16c);
  DEF_BIT (28, avx);
  DEF_BIT (27, osxsave);
  DEF_BIT (26, xsave);
  DEF_BIT (25, aes);
  DEF_BIT (24, tsc_deadline);
  DEF_BIT (23, popcnt);
  DEF_BIT (22, movbe);
  DEF_BIT (21, x2apic);
  DEF_BIT (20, sse4_2);
  DEF_BIT (19, sse4_1);
  DEF_BIT (18, dca);
  DEF_BIT (17, pcid);
  // Bit 16 is reserved.
  DEF_BIT (15, pdcm);
  DEF_BIT (14, xtpr);
  DEF_BIT (13, cmpxchg16b);
  DEF_BIT (12, fma);
  DEF_BIT (11, sdbg);
  DEF_BIT (10, cnxt_id);
  DEF_BIT (9, ssse3);
  DEF_BIT (8, tm2);
  DEF_BIT (7, eist);
  DEF_BIT (6, smx);
  DEF_BIT (5, vmx);
  DEF_BIT (4, ds_cpl);
  DEF_BIT (3, monitor);
  DEF_BIT (2, dtes64);
  DEF_BIT (1, pclmulqdq);
  DEF_BIT (0, sse3);
};

// [intel/vol2]: Table 3-11.  More on Feature Information Returned in the EDX Register.
// [amd/vol3]: E.3.6  Function 7h—Structured Extended Feature Identifiers.
struct cpuid_feature_flags_d
    : public cpuid_io_value_base<cpuid_feature_flags_d, 0x1, 0x0,
                                 cpuid_io::EDX, hwreg::enable_printer>
{
  DEF_BIT (31, pbe);
  // Bit 30 is reserved.
  DEF_BIT (29, tm);
  DEF_BIT (28, htt);
  DEF_BIT (27, ss);
  DEF_BIT (26, sse2);
  DEF_BIT (25, sse);
  DEF_BIT (24, fxsr);
  DEF_BIT (23, mmx);
  DEF_BIT (22, acpi);
  DEF_BIT (21, ds);
  // Bit 20 is reserved.
  DEF_BIT (19, clfsh);
  DEF_BIT (18, psn);
  DEF_BIT (17, pse36);
  DEF_BIT (16, pat);
  DEF_BIT (15, cmov);
  DEF_BIT (14, mca);
  DEF_BIT (13, pge);
  DEF_BIT (12, mtrr);
  DEF_BIT (11, sep);
  // Bit 10 is reserved.
  DEF_BIT (9, apic);
  DEF_BIT (8, cx8);
  DEF_BIT (7, mce);
  DEF_BIT (6, pae);
  DEF_BIT (5, msr);
  DEF_BIT (4, tsc);
  DEF_BIT (3, pse);
  DEF_BIT (2, de);
  DEF_BIT (1, vme);
  DEF_BIT (0, fpu);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x4.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.3.3  Functions 2h–4h—Reserved.
//---------------------------------------------------------------------------//

enum class x86_cache_type : uint8_t
{
  NONE = 0,
  DATA = 1,
  INSTRUCTION = 2,
  UNIFIED = 3,
};

ktl::string_view to_string (x86_cache_type type);

struct cpuid_cache_topology_a
    : public hwreg::register_base<cpuid_cache_topology_a, uint32_t>
{
  DEF_FIELD (31, 26, max_cores); // Reserved on AMD.
  DEF_FIELD (25, 14, max_sharing_logical_processors);
  // Bits [13:10] are reserved.
  DEF_BIT (9, fully_associative);
  DEF_BIT (8, self_initializing);
  DEF_FIELD (7, 5, cache_level);
  DEF_ENUM_FIELD (x86_cache_type, 4, 0, cache_type);
};

struct cpuid_cache_topology_b
    : public hwreg::register_base<cpuid_cache_topology_b, uint32_t>
{
  DEF_FIELD (31, 22, ways);
  DEF_FIELD (21, 12, physical_line_partitions);
  DEF_FIELD (11, 0, system_coherency_line_size);
};

struct cpuid_cache_topology_c
    : public hwreg::register_base<cpuid_cache_topology_c, uint32_t>
{
  DEF_FIELD (31, 0, sets);
};

struct cpuid_cache_topology_d
    : public hwreg::register_base<cpuid_cache_topology_d, uint32_t>
{
  // Bits [31:3] are reserved.
  DEF_BIT (2, complex_cache_indexing);
  DEF_BIT (1, inclusive);
  DEF_BIT (0, wbinvd);
};

template <uint32_t Subleaf>
using cpuid_intel_cache_topology_a
    = cpuid_io_value<cpuid_cache_topology_a, 0x4, Subleaf, cpuid_io::EAX>;

template <uint32_t Subleaf>
using cpuid_intel_cache_topology_b
    = cpuid_io_value<cpuid_cache_topology_b, 0x4, Subleaf, cpuid_io::EBX>;

template <uint32_t Subleaf>
using cpuid_intel_cache_topology_c
    = cpuid_io_value<cpuid_cache_topology_c, 0x4, Subleaf, cpuid_io::ECX>;

template <uint32_t Subleaf>
using cpuid_intel_cache_topology_d
    = cpuid_io_value<cpuid_cache_topology_d, 0x4, Subleaf, cpuid_io::EDX>;

//---------------------------------------------------------------------------//
// Leaf/Function 0x5.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.3.4  Function 5h—Monitor and MWait Features.
//---------------------------------------------------------------------------//

struct cpuid_monitor_mwait_a
    : public cpuid_io_value_base<cpuid_monitor_mwait_a, 0x5, 0x0,
                                 cpuid_io::EAX>
{
  DEF_RSVDZ_FIELD (31, 16);
  DEF_FIELD (15, 0, smallest_monitor_line_size);
};

struct cpuid_monitor_mwait_b
    : public cpuid_io_value_base<cpuid_monitor_mwait_b, 0x5, 0x0,
                                 cpuid_io::EBX>
{
  DEF_RSVDZ_FIELD (31, 16);
  DEF_FIELD (15, 0, largest_monitor_line_size);
};

struct cpuid_monitor_mwait_c
    : public cpuid_io_value_base<cpuid_monitor_mwait_c, 0x5, 0x0,
                                 cpuid_io::ECX>
{
  // Bits [31: 2] are reserved.
  DEF_BIT (1, ibe);
  DEF_BIT (0, emx);
};

struct cpuid_monitor_mwait_d
    : public cpuid_io_value_base<cpuid_monitor_mwait_d, 0x5, 0x0,
                                 cpuid_io::EDX>
{
  DEF_FIELD (31, 28, c7_sub_c_states);
  DEF_FIELD (27, 24, c6_sub_c_states);
  DEF_FIELD (23, 20, c5_sub_c_states);
  DEF_FIELD (19, 16, c4_sub_c_states);
  DEF_FIELD (15, 12, c3_sub_c_states);
  DEF_FIELD (11, 8, c2_sub_c_states);
  DEF_FIELD (7, 4, c1_sub_c_states);
  DEF_FIELD (3, 0, c0_sub_c_states);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x6.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.3.5  Function 6h—Power Management Related Features.
//---------------------------------------------------------------------------//

struct cpuid_thermal_and_power_feature_flags_a
    : public cpuid_io_value_base<cpuid_thermal_and_power_feature_flags_a, 0x6,
                                 0x0, cpuid_io::EAX>
{
  // Bits [31:21] are reserved.
  DEF_BIT (20, ignoring_idle_logical_processor_hwp);
  DEF_BIT (19, hw_feedback);
  DEF_BIT (18, fast_access_mode);
  DEF_BIT (17, flexible_hwp);
  DEF_BIT (16, hwp_peci_override);
  DEF_BIT (15, hwp_capabilities);
  DEF_BIT (14, turbo_max);
  DEF_BIT (13, hdc);
  // Bit 12 is reserved.
  DEF_BIT (11, hwp_package_level_request);
  DEF_BIT (10, hwp_epp);
  DEF_BIT (9, hwp_activity_window);
  DEF_BIT (8, hwp_notification);
  DEF_BIT (7, hwp);
  DEF_BIT (6, ptm);
  DEF_BIT (5, ecmd);
  DEF_BIT (4, pln);
  // Bit 3 is reserved.
  DEF_BIT (2, arat);
  DEF_BIT (1, turbo);
  DEF_BIT (0, digital_temperature_sensor);
};

struct cpuid_thermal_and_power_feature_flags_c
    : public cpuid_io_value_base<cpuid_thermal_and_power_feature_flags_c, 0x6,
                                 0x0, cpuid_io::ECX>
{
  DEF_RSVDZ_FIELD (31, 4);
  DEF_BIT (3, performance_energy_bias_preference);
  DEF_RSVDZ_FIELD (2, 1);
  DEF_BIT (0, hardware_coordination_feedback_capabality);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x7.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.3.6  Function 7h—Structured Extended Feature Identifier
//---------------------------------------------------------------------------//

// [amd/vol3]: E.3.6, CPUID Fn0000_0007_EBX_x0 Structured Extended Feature Identifiers (ECX=0).
struct cpuid_extended_feature_flags_b
    : public cpuid_io_value_base<cpuid_extended_feature_flags_b, 0x7, 0x0,
                                 cpuid_io::EBX, hwreg::enable_printer>
{
  DEF_BIT (31, avx512vl);
  DEF_BIT (30, avx512bw);
  DEF_BIT (29, sha);
  DEF_BIT (28, avx512cd);
  DEF_BIT (27, avx512er);
  DEF_BIT (26, avx512pf);
  DEF_BIT (25, intel_pt);
  DEF_BIT (24, clwb);
  DEF_BIT (23, clflushopt);
  // Bit 22 is reserved.
  DEF_BIT (21, avx512_ifma);
  DEF_BIT (20, smap);
  DEF_BIT (19, adx);
  DEF_BIT (18, rdseed);
  DEF_BIT (17, avx512dq);
  DEF_BIT (16, avx512f);
  DEF_BIT (15, rdt_a);
  DEF_BIT (14, mpx);
  DEF_BIT (13, fpu_cs_ds_deprecated);
  DEF_BIT (12, rdt_m);
  DEF_BIT (11, rtm);
  DEF_BIT (10, invpcid);
  DEF_BIT (9, erms);
  DEF_BIT (8, bmi2);
  DEF_BIT (7, smep);
  DEF_BIT (6, fdp_excptn_only_x87);
  DEF_BIT (5, avx2);
  DEF_BIT (4, hle);
  DEF_BIT (3, bmi1);
  DEF_BIT (2, sgx);
  DEF_BIT (1, tsc_adjust);
  DEF_BIT (0, fsgsbase);
};

struct cpuid_extended_feature_flags_c
    : public cpuid_io_value_base<cpuid_extended_feature_flags_c, 0x7, 0x0,
                                 cpuid_io::ECX, hwreg::enable_printer>
{
  DEF_BIT (31, pks);
  DEF_BIT (30, sgx_lc);
  // Bit 29 is reserved.
  DEF_BIT (28, movdir64b);
  DEF_BIT (27, movdiri);
  // Bit 26 is reserved.
  DEF_BIT (25, cldemote);
  // Bit 24 is reserved.
  DEF_BIT (23, kl);
  DEF_BIT (22, rdpid);
  // Bits [21:17] are 'The value of MAWAU used by the BNDLDX and BNDSTX instructions in 64-bit
  // mode.'
  DEF_BIT (16, la57);
  // Bit 15 is reserved.
  DEF_BIT (14, avx512_vpopcntdq);
  DEF_BIT (13, tme_en);
  DEF_BIT (12, avx512_bitalg);
  DEF_BIT (11, avx512_vnni);
  DEF_BIT (10, vpclmulqdq);
  DEF_BIT (9, vaes);
  DEF_BIT (8, gfni);
  DEF_BIT (7, cet_ss);
  DEF_BIT (6, avx512_vbmi2);
  DEF_BIT (5, waitpkg);
  DEF_BIT (4, ospke);
  DEF_BIT (3, pku);
  DEF_BIT (2, umip);
  DEF_BIT (1, avx512_vbmi);
  DEF_BIT (0, prefetchwt1);
};

struct cpuid_extended_feature_flags_d
    : public cpuid_io_value_base<cpuid_extended_feature_flags_d, 0x7, 0x0,
                                 cpuid_io::EDX>
{
  DEF_BIT (31, ssbd);
  DEF_BIT (30, ia32_core_capabilities);
  DEF_BIT (29, ia32_arch_capabilities);
  DEF_BIT (28, l1d_flush);
  DEF_BIT (27, stibp);
  DEF_BIT (26, ibrs_ibpb);
  // Bits [25:21] are reserved.
  DEF_BIT (20, cet_ibt);
  // Bit 19 is reserved.
  DEF_BIT (18, pconfig);
  // Bits [17:16] are reserved.
  DEF_BIT (15, hybrid);
  DEF_BIT (14, serialize);
  // Bits [13:11] are reserved.
  DEF_BIT (10, md_clear);
  // Bit 9 is reserved.
  DEF_BIT (8, avx512_vp2intersect);
  // Bits [7:5] are reserved.
  DEF_BIT (4, fsrm);
  DEF_BIT (3, avx512_4fmaps);
  DEF_BIT (2, avx512_4vnniw);
  // Bits [1:0] are reserved.
};

//---------------------------------------------------------------------------//
// Leaf/Function 0xa.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
//---------------------------------------------------------------------------//

struct cpuid_performance_monitoring_a
    : public cpuid_io_value_base<cpuid_performance_monitoring_a, 0xa, 0x0,
                                 cpuid_io::EAX>
{
  DEF_FIELD (31, 24, ebx_vector_length);
  DEF_FIELD (23, 16, general_counter_width);
  DEF_FIELD (15, 8, num_general_counters);
  DEF_FIELD (7, 0, version);
};

struct cpuid_performance_monitoring_b
    : public cpuid_io_value_base<cpuid_performance_monitoring_b, 0xa, 0x0,
                                 cpuid_io::EBX>
{
  DEF_RSVDZ_FIELD (31, 7);
  DEF_BIT (6, branch_mispredict_retired_event_unavailable);
  DEF_BIT (5, branch_instruction_retired_event_unavailable);
  DEF_BIT (4, last_level_cache_miss_event_unavailable);
  DEF_BIT (3, last_level_cache_reference_event_unavailable);
  DEF_BIT (2, reference_cycle_event_unavailable);
  DEF_BIT (1, instruction_retired_event_unavailable);
  DEF_BIT (0, core_cycle_event_unavailable);
};

struct cpuid_performance_monitoring_d
    : public cpuid_io_value_base<cpuid_performance_monitoring_d, 0xa, 0x0,
                                 cpuid_io::EDX>
{
  DEF_RSVDZ_FIELD (31, 16);
  DEF_BIT (15, anythread_deprecation);
  DEF_RSVDZ_FIELD (14, 13);
  DEF_FIELD (12, 5, fixed_counter_width);
  DEF_FIELD (4, 0, num_fixed_counters);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0xb.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
//---------------------------------------------------------------------------//

struct cpuid_topology_enumeration_a
    : public hwreg::register_base<cpuid_topology_enumeration_a, uint32_t>
{
  // Bits [31:5] are reserved
  DEF_FIELD (4, 0, next_level_apic_id_shift);
};

struct cpuid_topology_enumeration_b
    : public hwreg::register_base<cpuid_topology_enumeration_b, uint32_t>
{
  // Bits [31:16] are reserved
  DEF_FIELD (15, 0, num_logical_processors);
};

struct cpuid_topology_enumeration_c
    : public hwreg::register_base<cpuid_topology_enumeration_c, uint32_t>
{
  enum class topology_level_type : uint8_t
  {
    INVALID = 0,
    SMT = 1,
    CORE = 2,
    MODULE = 3,
    TILE = 4,
    DIE = 5,
  };

  // Bits [31:16] are reserved
  DEF_ENUM_FIELD (topology_level_type, 15, 8, level_type);
  DEF_FIELD (7, 0, level_number);
};

struct cpuid_topology_enumeration_d
    : public hwreg::register_base<cpuid_topology_enumeration_d, uint32_t>
{
  DEF_FIELD (31, 0, x2apic_id);
};

template <uint32_t Level>
using cpuid_v1_topology_enumeration_a
    = cpuid_io_value<cpuid_topology_enumeration_a, 0xb, Level, cpuid_io::EAX>;

template <uint32_t Level>
using cpuid_v1_topology_enumeration_b
    = cpuid_io_value<cpuid_topology_enumeration_b, 0xb, Level, cpuid_io::EBX>;

template <uint32_t Level>
using cpuid_v1_topology_enumeration_c
    = cpuid_io_value<cpuid_topology_enumeration_c, 0xb, Level, cpuid_io::ECX>;

template <uint32_t Level>
using cpuid_v1_topology_enumeration_d
    = cpuid_io_value<cpuid_topology_enumeration_d, 0xb, Level, cpuid_io::EDX>;

//---------------------------------------------------------------------------//
// Leaf/Function 0x14.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
//---------------------------------------------------------------------------//

struct cpuid_processor_trace_main_b
    : public cpuid_io_value_base<cpuid_processor_trace_main_b, 0x14, 0x0,
                                 cpuid_io::EBX>
{
  DEF_RSVDZ_FIELD (31, 6);
  DEF_BIT (5, power_event_trace);
  DEF_BIT (4, ptwrite);
  DEF_BIT (3, mtc);
  DEF_BIT (2, ip_filtering);
  DEF_BIT (1, psb);
  DEF_BIT (0, crc3_filtering);
};

struct cpuid_processor_trace_main_c
    : public cpuid_io_value_base<cpuid_processor_trace_main_c, 0x14, 0x0,
                                 cpuid_io::ECX>
{
  DEF_BIT (31, lip);
  DEF_RSVDZ_FIELD (30, 4);
  DEF_BIT (3, trace_transport);
  DEF_BIT (2, single_range_output);
  DEF_BIT (1, topa_multi);
  DEF_BIT (0, topa);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x1f.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
//---------------------------------------------------------------------------//

template <uint32_t Level>
using cpuid_v2_topology_enumeration_a
    = cpuid_io_value<cpuid_topology_enumeration_a, 0x1f, Level, cpuid_io::EAX>;

template <uint32_t Level>
using cpuid_v2_topology_enumeration_b
    = cpuid_io_value<cpuid_topology_enumeration_b, 0x1f, Level, cpuid_io::EBX>;

template <uint32_t Level>
using cpuid_v2_topology_enumeration_c
    = cpuid_io_value<cpuid_topology_enumeration_c, 0x1f, Level, cpuid_io::ECX>;

template <uint32_t Level>
using cpuid_v2_topology_enumeration_d
    = cpuid_io_value<cpuid_topology_enumeration_d, 0x1f, Level, cpuid_io::EDX>;

//---------------------------------------------------------------------------//
// Leaves/Functions 0x4000'0000 - 0x4fff'ffff.
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
//
// This range is reserved by convention for hypervisors: the original RFC can be
// found at https://lwn.net/Articles/301888.
//
// Intel documents that "No existing or future CPU will return processor
// identification or feature information if the initial EAX value is in the
// range 40000000H to 4FFFFFFFH."
//---------------------------------------------------------------------------//

struct cpuid_maximum_hypervisor_leaf
    : public cpuid_io_value_base<cpuid_maximum_hypervisor_leaf, 0x4000'0000,
                                 0x0, cpuid_io::EAX>
{
  DEF_FIELD (31, 0, leaf);
};

struct cpuid_hypervisor_name_b
    : public cpuid_io_value_base<cpuid_hypervisor_name_b, 0x4000'0000, 0x0,
                                 cpuid_io::EBX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_hypervisor_name_c
    : public cpuid_io_value_base<cpuid_hypervisor_name_c, 0x4000'0000, 0x0,
                                 cpuid_io::ECX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_hypervisor_name_d
    : public cpuid_io_value_base<cpuid_hypervisor_name_d, 0x4000'0000, 0x0,
                                 cpuid_io::EDX>
{
  DEF_FIELD (31, 0, value);
};

// hypervisor_name is a simple class that serves to hold the content of a
// hypervisor's name (or "vendor string").
class hypervisor_name
{
public:
  template <typename CpuidIoProvider>
  explicit hypervisor_name (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    // Check if we are actually within a hypervisor.
    if (io.template read<cpuid_feature_flags_c> ().hypervisor ())
      {
        const uint32_t values[] = {
          io.template read<cpuid_hypervisor_name_b> ().value (),
          io.template read<cpuid_hypervisor_name_c> ().value (),
          io.template read<cpuid_hypervisor_name_d> ().value (),
        };
        static_assert (SIZE == sizeof (values));
        memcpy (m_str.data (), values, SIZE);
      }
    else
      {
        m_str[0] = '\0';
      }
  }

  // Returns a string representation of name of the hypervisor, valid for as
  // long as the associated hypervisor_name is in scope.
  ktl::string_view
  name () const
  {
    ktl::string_view name{ m_str.data (), m_str.size () };
    return name.substr (0, name.find_first_of ('\0'));
  }

private:
  static constexpr size_t SIZE = 12;
  ktl::array<char, SIZE> m_str;
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'0000
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.4.1  Function 8000_0000h—Maximum Extended Function Number and Vendor String
//---------------------------------------------------------------------------//

// [amd/vol3]: CPUID Fn8000_0000_EAX Largest Extended Function Number
struct cpuid_maximum_extended_leaf
    : public cpuid_io_value_base<cpuid_maximum_extended_leaf, 0x8000'0000, 0x0,
                                 cpuid_io::EAX>
{
  DEF_FIELD (31, 0, leaf);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'0001
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.4.2  Function 8000_0001h—Extended Processor and Processor Feature Identifiers.
//---------------------------------------------------------------------------//

// Despite Intel implementing (parts of) the 0x8000'0000 feature set, we
// namespace these features under "AMD", as it was pragmatically following
// AMD's lead, and as Intel has already nabbed the more appropriate name of
// "extended features" - this being the extended leaf range - with leaf 0x7.
//
// TODO(https://fxbug.dev/42147424): Pass hwreg::enable_printer when safe to do so.

struct cpuid_amd_feature_flags_c
    : public cpuid_io_value_base<cpuid_amd_feature_flags_c, 0x8000'0001, 0x0,
                                 cpuid_io::ECX>
{
  // Bits [31:28] are reserved.
  DEF_BIT (27, perf_tsc);
  DEF_BIT (26, data_breakpoint_extension);
  // Bit 25 is reserved.
  DEF_BIT (24, perf_ctr_ext_nb);
  DEF_BIT (23, perf_ctr_ext_core);
  DEF_BIT (22, topology_extensions);
  DEF_BIT (21, tbm);
  // Bits [20:17] are reserved.
  DEF_BIT (16, fma4);
  DEF_BIT (15, lwp);
  // Bit 14 is reserved.
  DEF_BIT (13, wdt);
  DEF_BIT (12, skinit);
  DEF_BIT (11, xop);
  DEF_BIT (10, ibs);
  DEF_BIT (9, osvw);
  DEF_BIT (8, prefetchw);
  DEF_BIT (7, misaligned_sse);
  DEF_BIT (6, sse4a);
  DEF_BIT (5, lzcnt);
  DEF_BIT (4, alt_move_cr8);
  DEF_BIT (3, ext_apic_space);
  DEF_BIT (2, svm);
  DEF_BIT (1, cmp_legacy);
  DEF_BIT (0, lahf_sahf);
};

struct cpuid_amd_feature_flags_d
    : public cpuid_io_value_base<cpuid_amd_feature_flags_d, 0x8000'0001, 0x0,
                                 cpuid_io::EDX>
{
  DEF_BIT (31, has_3dnow);
  DEF_BIT (30, has_3dnow_ext);
  DEF_BIT (29, lm);
  // Bit 28 is reserved.
  DEF_BIT (27, rdtscp);
  DEF_BIT (26, page1gb);
  DEF_BIT (25, ffxsr);
  DEF_BIT (24, fxsr);
  DEF_BIT (23, mmx);
  DEF_BIT (22, mmx_ext);
  // Bit 21 is reserved.
  DEF_BIT (20, nx);
  // Bits [19:18] are reserved.
  DEF_BIT (17, pse36);
  DEF_BIT (16, pat);
  DEF_BIT (15, cmov);
  DEF_BIT (14, mca);
  DEF_BIT (13, pge);
  DEF_BIT (12, mtrr);
  DEF_BIT (11, syscall_sysret);
  // Bit 10 is reserved.
  DEF_BIT (9, apic);
  DEF_BIT (8, cmpxchg8b);
  DEF_BIT (7, mce);
  DEF_BIT (6, pae);
  DEF_BIT (5, msr);
  DEF_BIT (4, tsc);
  DEF_BIT (3, pse);
  DEF_BIT (2, de);
  DEF_BIT (1, vme);
  DEF_BIT (0, fpu);
};

//---------------------------------------------------------------------------//
// Leaves/Functions 0x8000'0002 - 0x8000'0004
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.4.3  Functions 8000_0002h–8000_0004h—Extended Processor Name String
//---------------------------------------------------------------------------//

// The 2,3,4 below refer to the low digit of the leaf number and not the
// express (zero-based) index into how the combine to form the processor name
// string.
struct cpuid_processor_name2_a
    : public cpuid_io_value_base<cpuid_processor_name2_a, 0x8000'0002, 0x0,
                                 cpuid_io::EAX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name2_b
    : public cpuid_io_value_base<cpuid_processor_name2_b, 0x8000'0002, 0x0,
                                 cpuid_io::EBX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name2_c
    : public cpuid_io_value_base<cpuid_processor_name2_c, 0x8000'0002, 0x0,
                                 cpuid_io::ECX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name2_d
    : public cpuid_io_value_base<cpuid_processor_name2_d, 0x8000'0002, 0x0,
                                 cpuid_io::EDX>
{
  DEF_FIELD (31, 0, value);
};

struct cpuid_processor_name3_a
    : public cpuid_io_value_base<cpuid_processor_name3_a, 0x8000'0003, 0x0,
                                 cpuid_io::EAX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name3_b
    : public cpuid_io_value_base<cpuid_processor_name3_b, 0x8000'0003, 0x0,
                                 cpuid_io::EBX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name3_c
    : public cpuid_io_value_base<cpuid_processor_name3_c, 0x8000'0003, 0x0,
                                 cpuid_io::ECX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name3_d
    : public cpuid_io_value_base<cpuid_processor_name3_d, 0x8000'0003, 0x0,
                                 cpuid_io::EDX>
{
  DEF_FIELD (31, 0, value);
};

struct cpuid_processor_name4_a
    : public cpuid_io_value_base<cpuid_processor_name4_a, 0x8000'0004, 0x0,
                                 cpuid_io::EAX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name4_b
    : public cpuid_io_value_base<cpuid_processor_name4_b, 0x8000'0004, 0x0,
                                 cpuid_io::EBX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name4_c
    : public cpuid_io_value_base<cpuid_processor_name4_c, 0x8000'0004, 0x0,
                                 cpuid_io::ECX>
{
  DEF_FIELD (31, 0, value);
};
struct cpuid_processor_name4_d
    : public cpuid_io_value_base<cpuid_processor_name4_d, 0x8000'0004, 0x0,
                                 cpuid_io::EDX>
{
  DEF_FIELD (31, 0, value);
};

// processor_name is a simple class that serves to hold the content of a
// processor name (or "brand string" in Intel-speak), a general identifier.
class processor_name
{
public:
  template <typename CpuidIoProvider>
  explicit processor_name (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    // The name string needs leaves 0x8000'0002-0x8000'0004.
    if (io.template read<cpuid_maximum_extended_leaf> ().leaf ()
        >= cpuid_processor_name4_d::LEAF)
      {
        const uint32_t values[] = {
          io.template read<cpuid_processor_name2_a> ().value (),
          io.template read<cpuid_processor_name2_b> ().value (),
          io.template read<cpuid_processor_name2_c> ().value (),
          io.template read<cpuid_processor_name2_d> ().value (),
          io.template read<cpuid_processor_name3_a> ().value (),
          io.template read<cpuid_processor_name3_b> ().value (),
          io.template read<cpuid_processor_name3_c> ().value (),
          io.template read<cpuid_processor_name3_d> ().value (),
          io.template read<cpuid_processor_name4_a> ().value (),
          io.template read<cpuid_processor_name4_b> ().value (),
          io.template read<cpuid_processor_name4_c> ().value (),
          io.template read<cpuid_processor_name4_d> ().value (),
        };
        static_assert (SIZE == sizeof (values));
        memcpy (m_str.data (), values, SIZE);
      }
    else
      {
        m_str[0] = '\0';
      }
  }

  processor_name () = delete;

  // Returns a string representation of name of the processor, valid for as
  // long as the associated processor_name is in scope.
  ktl::string_view
  name () const
  {
    ktl::string_view name{ m_str.data (), m_str.size () };
    return name.substr (0, name.find ('\0'));
  }

private:
  static constexpr size_t SIZE = 48;
  ktl::array<char, SIZE> m_str;
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'0005
//
// [amd/vol3]: E.4.4  Function 8000_0005h — L1 Cache and TLB Information.
//---------------------------------------------------------------------------//

struct cpuid_l1_cache_information
    : public hwreg::register_base<cpuid_l1_cache_information, uint32_t>
{
  // The value of the associativity field representing full associativity.
  static constexpr uint8_t FULLY_ASSOCIATIVE = 0xff;

  DEF_FIELD (31, 24, size_kb);
  DEF_FIELD (23, 16, assoc);
  DEF_FIELD (15, 8, lines_per_tag);
  DEF_FIELD (7, 0, line_size);

  // Indeterminate if zero.
  size_t ways_of_associativity () const;

  // Indeterminate if ktl::nullopt.
  ktl::optional<bool> fully_associative () const;
};

using cpuid_l1_data_cache_information
    = cpuid_io_value<cpuid_l1_cache_information, 0x8000'0005, 0,
                     cpuid_io::ECX>;

using cpuid_l1_instruction_cache_information
    = cpuid_io_value<cpuid_l1_cache_information, 0x8000'0005, 0,
                     cpuid_io::EDX>;

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'0006
//
// [amd/vol3]: E.4.5  Function 8000_0006h—L2 Cache and TLB and L3 Cache Information.
//---------------------------------------------------------------------------//

enum class cpuid_l2_l3_associativity : uint8_t
{
  DISABLED = 0x0,
  DIRECT_MAPPED = 0x1,
  VALUE_2WAY = 0x2,
  VALUE_3WAY = 0x3,
  VALUE_4WAY = 0x4,
  VALUE_6WAY = 0x5,
  VALUE_8WAY = 0x6,
  // 0x7 is reserved.
  VALUE_16WAY = 0x8,
  SEE_LEAF0X8000001D = 0x9,
  VALUE_32WAY = 0xa,
  VALUE_48WAY = 0xb,
  VALUE_64WAY = 0xc,
  VALUE_96WAY = 0xd,
  VALUE_128WAY = 0xe,
  FULLY_ASSOCIATIVE = 0xf,
  // 0x10-0xff are reserved.
};

struct cpuid_l2_cache_information
    : public cpuid_io_value_base<cpuid_l2_cache_information, 0x8000'0006, 0,
                                 cpuid_io::ECX>
{
  DEF_FIELD (31, 16, size_kb);
  DEF_ENUM_FIELD (cpuid_l2_l3_associativity, 15, 12, assoc);
  DEF_FIELD (11, 8, lines_per_tag);
  DEF_FIELD (7, 0, line_size);

  // Indeterminate if zero.
  size_t ways_of_associativity () const;

  // Indeterminate if ktl::nullopt.
  ktl::optional<bool> fully_associative () const;
};

struct cpuid_l3_cache_information
    : public cpuid_io_value_base<cpuid_l3_cache_information, 0x8000'0006, 0,
                                 cpuid_io::EDX>
{
  DEF_FIELD (31, 18, size);
  // Bits [17:16] are reserved.
  DEF_ENUM_FIELD (cpuid_l2_l3_associativity, 15, 12, assoc);
  DEF_FIELD (11, 8, lines_per_tag);
  DEF_FIELD (7, 0, line_size);

  // Indeterminate if zero.
  size_t ways_of_associativity () const;

  // Indeterminate if ktl::nullopt.
  ktl::optional<bool> fully_associative () const;
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'0007
//
// [amd/vol3]: E.4.6  Function 8000_0007h—Processor Power Management and RAS Capabilities.
//---------------------------------------------------------------------------//

struct cpuid_advanced_power_feature_flags
    : public cpuid_io_value_base<cpuid_advanced_power_feature_flags,
                                 0x8000'0007, 0x0, cpuid_io::EDX>
{
  // Bits [31:13] are reserved.
  DEF_BIT (12, proc_power_reporting);
  DEF_BIT (11, proc_feedback_interface);
  DEF_BIT (10, eff_freq);
  DEF_BIT (9, cpb);
  DEF_BIT (8, tsc_invariant);
  DEF_BIT (7, hw_pstate);
  DEF_BIT (6, has_100mhz_steps);
  // Bit 5 is reserved.
  DEF_BIT (4, tm);
  DEF_BIT (3, ttp);
  DEF_BIT (2, vid);
  DEF_BIT (1, fid);
  DEF_BIT (0, ts);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'0008
//
// [intel/vol2]: Table 3-8.  Information Returned by CPUID Instruction.
// [amd/vol3]: E.4.7  Function 8000_0008h—Processor Capacity Parameters and
// Extended Feature Identification.
//---------------------------------------------------------------------------//

struct cpuid_address_size_info
    : public cpuid_io_value_base<cpuid_address_size_info, 0x8000'0008, 0x0,
                                 cpuid_io::EAX>
{
  // Bits [31:24] are reserved.
  DEF_FIELD (23, 16, guest_phys_addr_bits);
  DEF_FIELD (15, 8, linear_addr_bits);
  DEF_FIELD (7, 0, phys_addr_bits);
};

// [amd/ibc] details bits [18:14] and 12.
// [amd/ssbd] details bits [26:24].
struct cpuid_extended_amd_feature_flags_b
    : public cpuid_io_value_base<cpuid_extended_amd_feature_flags_b,
                                 0x8000'0008, 0x0, cpuid_io::EBX>
{
  // Bits [32:27] are reserved.
  DEF_BIT (26, ssb_no);
  DEF_BIT (25, virt_ssbd);
  DEF_BIT (24, ssbd);
  // Bits [23:19] are reserved.
  DEF_BIT (18, prefers_ibrs);
  DEF_BIT (17, stibp_always_on);
  DEF_BIT (16, ibrs_always_on);
  DEF_BIT (15, stibp);
  DEF_BIT (14, ibrs);
  // Bit 13 is reserved.
  DEF_BIT (12, ibpb);
  // Bits [11:10] are reserved.
  DEF_BIT (9, wbnoinvd);
  DEF_BIT (8, mcommit);
  // Bits [7:5] are reserved.
  DEF_BIT (4, rdpru);
  // Bit 3 is reserved.
  DEF_BIT (2, rstr_fp_err_ptrs);
  DEF_BIT (1, inst_ret_cnt_msr);
  DEF_BIT (0, clzero);
};

struct cpuid_extended_size_info
    : public cpuid_io_value_base<cpuid_extended_size_info, 0x8000'0008, 0x0,
                                 cpuid_io::ECX>
{
  enum class perf_timestamp_counter_size : uint8_t
  {
    VALUE_40BITS = 0b00,
    VALUE_48BITS = 0b01,
    VALUE_56BITS = 0b10,
    VALUE_64BITS = 0b11,
  };

  // Bits [31:18] are reserved.
  DEF_ENUM_FIELD (perf_timestamp_counter_size, 17, 16, perf_tsc_size);
  DEF_FIELD (15, 12, apic_id_size);
  // Bits [11:8] are reserved.
  DEF_FIELD (7, 0, nc);
};

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'001d
//
// [amd/vol3]: E.4.15  Function 8000_001Dh—Cache Topology Information.
//---------------------------------------------------------------------------//

template <uint32_t Subleaf>
using cpuid_amd_cache_topology_a
    = cpuid_io_value<cpuid_cache_topology_a, 0x8000'001d, Subleaf,
                     cpuid_io::EAX>;

template <uint32_t Subleaf>
using cpuid_amd_cache_topology_b
    = cpuid_io_value<cpuid_cache_topology_b, 0x8000'001d, Subleaf,
                     cpuid_io::EBX>;

template <uint32_t Subleaf>
using cpuid_amd_cache_topology_c
    = cpuid_io_value<cpuid_cache_topology_c, 0x8000'001d, Subleaf,
                     cpuid_io::ECX>;

template <uint32_t Subleaf>
using cpuid_amd_cache_topology_d
    = cpuid_io_value<cpuid_cache_topology_d, 0x8000'001d, Subleaf,
                     cpuid_io::EDX>;

//---------------------------------------------------------------------------//
// Leaf/Function 0x8000'001e
//
// [amd/vol3]: E.4.16  Function 8000_001Eh—Processor Topology Information.
//---------------------------------------------------------------------------//

struct cpuid_extended_apic_id
    : public cpuid_io_value_base<cpuid_extended_apic_id, 0x8000'001e, 0x0,
                                 cpuid_io::EAX>
{
  DEF_FIELD (31, 0, x2apic_id);
};

struct cpuid_compute_unit_info
    : public cpuid_io_value_base<cpuid_compute_unit_info, 0x8000'001e, 0x0,
                                 cpuid_io::EBX>
{
  // Bits [31:16] are reserved.
  DEF_FIELD (15, 8, threads_per_compute_unit);
  DEF_FIELD (7, 0, compute_unit_id);
};

struct cpuid_node_info
    : public cpuid_io_value_base<cpuid_node_info, 0x8000'001e, 0x0,
                                 cpuid_io::ECX>
{
  // Bits [31:11] are reserved.
  DEF_FIELD (10, 8, nodes_per_package);
  DEF_FIELD (7, 0, node_id);
};

// Whether the leaf associated with a given CPUID value type is supported.
template <typename cpuid_value_type, typename CpuidIoProvider>
inline bool
cpuid_supports (CpuidIoProvider &&cpuid_arg)
{
  auto &&cpuid = ktl::forward<CpuidIoProvider> (cpuid_arg);
  if constexpr (cpuid_value_type::LEAF >= 0x8000'0000)
    {
      auto max = cpuid.template read<cpuid_maximum_extended_leaf> ().leaf ();

      // [amd/vol3]: E.4.15  Function 8000_001Dh—Cache Topology Information.
      // [amd/vol3]: E.4.16  Function 8000_001Eh—Processor Topology Information.
      //
      // If topology extensions are not advertised, these leaves are reserved.
      if constexpr (cpuid_value_type::LEAF == 0x8000'001d
                    || cpuid_value_type::LEAF == 0x8000'001e)
        {
          return (cpuid_value_type::LEAF <= max)
                 && cpuid.template read<cpuid_amd_feature_flags_c> ()
                        .topology_extensions ();
        }
      else
        {
          return cpuid_value_type::LEAF <= max;
        }
    }
  else if constexpr (cpuid_value_type::LEAF >= 0x4000'0000)
    {
      auto max = cpuid.template read<cpuid_maximum_hypervisor_leaf> ().leaf ();
      return cpuid_value_type::LEAF <= max;
    }
  else
    {
      auto max = cpuid.template read<cpuid_maximum_leaf> ().leaf ();
      return cpuid_value_type::LEAF <= max;
    }
}

} // namespace arch

#endif // LIB_ARCH_X86_CPUID_H
