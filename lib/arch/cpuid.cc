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

#include <lib/arch/x86/cpuid.h>

namespace arch
{

namespace
{

constexpr ktl::optional<bool>
is_fully_associative (cpuid_l2_l3_associativity assoc)
{
  switch (assoc)
    {
    case cpuid_l2_l3_associativity::DISABLED:
      return ktl::nullopt;
    case cpuid_l2_l3_associativity::FULLY_ASSOCIATIVE:
      return true;
    default:
      return false;
    }
}

constexpr size_t
to_ways (cpuid_l2_l3_associativity assoc)
{
  switch (assoc)
    {
    case cpuid_l2_l3_associativity::DISABLED:
    case cpuid_l2_l3_associativity::SEE_LEAF0X8000001D:
    case cpuid_l2_l3_associativity::FULLY_ASSOCIATIVE:
      return 0;
    case cpuid_l2_l3_associativity::DIRECT_MAPPED:
      return 1;
    case cpuid_l2_l3_associativity::VALUE_2WAY:
      return 2;
    case cpuid_l2_l3_associativity::VALUE_3WAY:
      return 3;
    case cpuid_l2_l3_associativity::VALUE_4WAY:
      return 4;
    case cpuid_l2_l3_associativity::VALUE_6WAY:
      return 6;
    case cpuid_l2_l3_associativity::VALUE_8WAY:
      return 8;
    case cpuid_l2_l3_associativity::VALUE_16WAY:
      return 16;
    case cpuid_l2_l3_associativity::VALUE_32WAY:
      return 32;
    case cpuid_l2_l3_associativity::VALUE_48WAY:
      return 48;
    case cpuid_l2_l3_associativity::VALUE_64WAY:
      return 64;
    case cpuid_l2_l3_associativity::VALUE_96WAY:
      return 96;
    case cpuid_l2_l3_associativity::VALUE_128WAY:
      return 128;
    }
  return 0;
}

} // namespace

ktl::string_view
to_string (vendor vendor)
{
  switch (vendor)
    {
    case vendor::UNKNOWN:
      return "Unknown";
    case vendor::INTEL:
      return "Intel";
    case vendor::AMD:
      return "AMD";
    }
  __builtin_unreachable ();
}

ktl::string_view
to_string (microarchitecture microarch)
{
  switch (microarch)
    {
    case microarchitecture::UNKNOWN:
      return "Unknown";
    case microarchitecture::INTEL_CORE2:
      return "Intel Core 2";
    case microarchitecture::INTEL_NEHALEM:
      return "Intel Nehalem";
    case microarchitecture::INTEL_WESTMERE:
      return "Intel Westmere";
    case microarchitecture::INTEL_SANDY_BRIDGE:
      return "Intel Sandy Bridge";
    case microarchitecture::INTEL_IVY_BRIDGE:
      return "Intel Ivy Bridge";
    case microarchitecture::INTEL_BROADWELL:
      return "Intel Broadwell";
    case microarchitecture::INTEL_HASWELL:
      return "Intel Haswell";
    case microarchitecture::INTEL_SKYLAKE:
      return "Intel Skylake";
    case microarchitecture::INTEL_SKYLAKE_SERVER:
      return "Intel Skylake (server)";
    case microarchitecture::INTEL_CANNON_LAKE:
      return "Intel Cannon Lake";
    case microarchitecture::INTEL_ICE_LAKE:
      return "Intel Ice Lake";
    case microarchitecture::INTEL_TIGER_LAKE:
      return "Intel Tiger Lake";
    case microarchitecture::INTEL_ALDER_LAKE:
      return "Intel Alder Lake";
    case microarchitecture::INTEL_RAPTOR_LAKE:
      return "Intel Raptor Lake";
    case microarchitecture::INTEL_BONNELL:
      return "Intel Bonnell";
    case microarchitecture::INTEL_SALTWELL:
      return "Intel Saltwell";
    case microarchitecture::INTEL_SILVERMONT:
      return "Intel Silvermont";
    case microarchitecture::INTEL_AIRMONT:
      return "Intel Airmont";
    case microarchitecture::INTEL_GOLDMONT:
      return "Intel Goldmont";
    case microarchitecture::INTEL_GOLDMONT_PLUS:
      return "Intel Goldmont Plus";
    case microarchitecture::INTEL_TREMONT:
      return "Intel Tremont";
    case microarchitecture::AMD_FAMILY_BULLDOZER:
      return "AMD Bulldozer";
    case microarchitecture::AMD_FAMILY_JAGUAR:
      return "AMD Jaguar";
    case microarchitecture::AMD_FAMILY_ZEN:
      return "AMD Zen 1-2";
    case microarchitecture::AMD_FAMILY_ZEN3:
      return "AMD Zen 3-4";
    }
  __builtin_unreachable ();
}

uint8_t
cpuid_version_info::family () const
{
  if (base_family () == 0xf)
    {
      return (static_cast<uint8_t> (base_family () + extended_family ()));
    }
  return static_cast<uint8_t> (base_family ());
}

uint8_t
cpuid_version_info::model () const
{
  if (base_family () == 0x6 || base_family () == 0xf)
    {
      return (static_cast<uint8_t> (extended_model () << 4))
             | static_cast<uint8_t> (base_model ());
    }
  return static_cast<uint8_t> (base_model ());
}

// TODO(https://fxbug.dev/42138852): check in a source of truth for this information and
// refer to that here.
microarchitecture
cpuid_version_info::get_microarchitecture (vendor vendor) const
{
  switch (vendor)
    {
    case vendor::INTEL:
      {
        // Table largely from https://en.wikichip.org/wiki/intel/cpuid
        switch (family ())
          {
          case 0x6:
            {
              switch (model ())
                {
                // Big cores
                case 0x0f: // Merom
                case 0x16: // Merom L
                case 0x17: // Penryn, Wolfdale, Yorkfield, Harpertown, QC
                case 0x1d: // Dunnington
                  return microarchitecture::INTEL_CORE2;
                case 0x1a: // Bloomfield, EP, WS
                case 0x1e: // Lynnfield, Clarksfield
                case 0x1f: // Auburndale, Havendale
                case 0x2e: // EX
                  return microarchitecture::INTEL_NEHALEM;
                case 0x25: // Arrandale, Clarkdale
                case 0x2c: // Gulftown, EP
                case 0x2f: // EX
                  return microarchitecture::INTEL_WESTMERE;
                case 0x2a: // M, H
                case 0x2d: // E, EN, EP
                  return microarchitecture::INTEL_SANDY_BRIDGE;
                case 0x3a: // M, H, Gladden
                case 0x3e: // E, EN, EP, EX
                  return microarchitecture::INTEL_IVY_BRIDGE;
                case 0x3c: // S
                case 0x3f: // E, EP, EX
                case 0x45: // ULT
                case 0x46: // GT3E
                  return microarchitecture::INTEL_HASWELL;
                case 0x3d: // U, Y, S
                case 0x47: // H, C, W
                case 0x56: // DE, Hewitt Lake
                case 0x4f: // E, EP, EX
                  return microarchitecture::INTEL_BROADWELL;
                case 0x4e: // Skylake Y, U
                case 0x5e: // Skylake DT, H, S
                case 0x8e: // Kaby Lake Y, U; Coffee Lake U; Whiskey Lake U; Amber Lake Y;
                  // Comet Lake U
                case 0x9e: // Kaby Lake T, H, S, X; Coffee Lake S, H, E
                case 0xa5: // Comet Lake S, H
                  return microarchitecture::INTEL_SKYLAKE;
                case 0x55: // Skylake SP, X, DE, W; Cascade Lake SP, X, W; Cooper Lake
                  return microarchitecture::INTEL_SKYLAKE_SERVER;
                case 0x66: // Cannon Lake U
                  return microarchitecture::INTEL_CANNON_LAKE;
                case 0x6a: // Ice Lake Server SP
                case 0x6c: // Ice Lake Server DE
                case 0x7d: // Ice Lake Y
                case 0x7e: // Ice Lake U
                  return microarchitecture::INTEL_ICE_LAKE;
                case 0x8c: // Tiger Lake UP
                case 0x8d: // Tiger Lake H
                  return microarchitecture::INTEL_TIGER_LAKE;
                case 0x97: // Alder Lake S
                case 0x9a: // Alder Lake H, P, U
                  return microarchitecture::INTEL_ALDER_LAKE;
                case 0xb7: // Raptor Lake S
                  return microarchitecture::INTEL_RAPTOR_LAKE;

                // Small cores
                case 0x1c: // Silverthorne, Diamondville, Pineview
                case 0x26: // Lincroft
                  return microarchitecture::INTEL_BONNELL;
                case 0x27: // Penwell
                case 0x35: // Cloverview
                case 0x36: // Cedarview
                  return microarchitecture::INTEL_SALTWELL;
                case 0x37: // Bay Trail
                case 0x4a: // Tangier
                case 0x4d: // Avoton, Rangeley
                case 0x5a: // Anniedale
                case 0x5d: // SoFIA
                  return microarchitecture::INTEL_SILVERMONT;
                case 0x4c: // Cherry Trail, Braswell
                  return microarchitecture::INTEL_AIRMONT;
                case 0x5c: // Apollo Lake, Broxton
                case 0x5f: // Denverton
                  return microarchitecture::INTEL_GOLDMONT;
                case 0x7a: // Gemini Lake
                  return microarchitecture::INTEL_GOLDMONT_PLUS;
                case 0x8a: // Lakefield
                case 0x96: // Elkhart Lake
                case 0x9c: // Jasper Lake
                  return microarchitecture::INTEL_TREMONT;
                }
              return microarchitecture::UNKNOWN;
            }
          }
        return microarchitecture::UNKNOWN;
      }
    case vendor::AMD:
      {
        // Table largely from https://en.wikichip.org/wiki/amd/cpuid
        switch (family ())
          {
          case 0x15: // Bulldozer/Piledriver/Steamroller/Excavator
            return microarchitecture::AMD_FAMILY_BULLDOZER;
          case 0x16: // Jaguar
            return microarchitecture::AMD_FAMILY_JAGUAR;
          case 0x17: // Zen 1 - 2
            return microarchitecture::AMD_FAMILY_ZEN;
          case 0x19: // Zen 3 - 4
            return microarchitecture::AMD_FAMILY_ZEN3;
          }
        return microarchitecture::UNKNOWN;
      }
    case vendor::UNKNOWN:
      return microarchitecture::UNKNOWN;
    }
  __builtin_unreachable ();
}

ktl::string_view
to_string (x86_cache_type type)
{
  switch (type)
    {
    case x86_cache_type::NONE:
      return "Null";
    case x86_cache_type::DATA:
      return "Data";
    case x86_cache_type::INSTRUCTION:
      return "Instruction";
    case x86_cache_type::UNIFIED:
      return "Unified";
    }
  return "";
}

ktl::optional<bool>
cpuid_l1_cache_information::fully_associative () const
{
  switch (assoc ())
    {
    case 0: // Disabled.
      return ktl::nullopt;
    case cpuid_l1_cache_information::FULLY_ASSOCIATIVE:
      return true;
    default:
      return false;
    }
}

size_t
cpuid_l1_cache_information::ways_of_associativity () const
{
  if (assoc () == cpuid_l1_cache_information::FULLY_ASSOCIATIVE)
    {
      return 0;
    }
  return assoc ();
}

ktl::optional<bool>
cpuid_l2_cache_information::fully_associative () const
{
  return is_fully_associative (assoc ());
}

size_t
cpuid_l2_cache_information::ways_of_associativity () const
{
  return to_ways (assoc ());
}

ktl::optional<bool>
cpuid_l3_cache_information::fully_associative () const
{
  return is_fully_associative (assoc ());
}

size_t
cpuid_l3_cache_information::ways_of_associativity () const
{
  return to_ways (assoc ());
}

} // namespace arch
