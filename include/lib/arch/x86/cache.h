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

#ifndef LIB_ARCH_X86_CACHE_H
#define LIB_ARCH_X86_CACHE_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>

#include <ktl/bit.h>
#include <ktl/optional.h>
#include <ktl/type_traits.h>

namespace arch
{

// Represents a single cache.
struct cpu_cache_level_info
{
  size_t level;
  x86_cache_type type;

  // The size, in KiB, of the cache available to each processor. In the case of
  // the last-level cache, however, this field might report the aggregate size
  // of all such caches on the package.
  size_t size_kb;

  // The number of sets in the cache available to each processor. In the case
  // of the last-level cache, however, this field might report the aggregate
  // number of sets across all such caches in the package.
  size_t number_of_sets = 0;             // Indeterminate if zero.
  size_t ways_of_associativity;          // Indeterminate if zero.
  ktl::optional<bool> fully_associative; // Indeterminate if ktl::nullopt.

  // The number of bits to shift an APIC ID to get the associated "share ID":
  // processors with coinciding share IDs share this cache. If ktl::nullopt,
  // then it is indeterminate what the cache's shift is.
  ktl::optional<size_t> share_id_shift = ktl::nullopt;
};

// Gives information on the set of caches in a package.
class cpu_cache_info
{
public:
  using iterator = const cpu_cache_level_info *;
  using const_iterator = iterator;

  template <typename CpuidIoProvider,
            // To avoid precedence over copy and move constructors.
            typename = ktl::enable_if_t<
                !ktl::is_same_v<CpuidIoProvider, cpu_cache_info>>>
  explicit cpu_cache_info (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    // We first try the Intel v2 leaves - and then the AMD v2 leaves.
    // Hypervisors on AMD hosts might lay CPUID values in the Intel style - and
    // there is no harm in doing this in general as AMD hardware will tend to
    // reserve these Intel leaves as zero.

    if (try_v2_topology<cpuid_intel_cache_topology_a,
                        cpuid_intel_cache_topology_b,
                        cpuid_intel_cache_topology_c, cpuid_maximum_leaf> (io))
      {
        return;
      }

    if (try_v2_topology<cpuid_amd_cache_topology_a, cpuid_amd_cache_topology_b,
                        cpuid_amd_cache_topology_c,
                        cpuid_maximum_extended_leaf> (io))
      {
        return;
      }

    // The extended leaves explicitly enumerate information about L1d, L1i, L2,
    // and L3, which was the original means of figuring out cache topology on
    // AMD.
    if (cpuid_supports<cpuid_l3_cache_information> (io))
      {
        const auto l1d = io.template read<cpuid_l1_data_cache_information> ();
        const auto l1i
            = io.template read<cpuid_l1_instruction_cache_information> ();
        const auto l2 = io.template read<cpuid_l2_cache_information> ();
        const auto l3 = io.template read<cpuid_l3_cache_information> ();

        m_caches[0] = {
          .level = 1,
          .type = x86_cache_type::DATA,
          .size_kb = l1d.size_kb (),
          .ways_of_associativity = l1d.ways_of_associativity (),
          .fully_associative = l1d.fully_associative (),
        };
        m_caches[1] = {
          .level = 1,
          .type = x86_cache_type::INSTRUCTION,
          .size_kb = l1i.size_kb (),
          .ways_of_associativity = l1i.ways_of_associativity (),
          .fully_associative = l1i.fully_associative (),
        };
        m_caches[2] = {
          .level = 2,
          .type = x86_cache_type::UNIFIED,
          .size_kb = l2.size_kb (),
          .ways_of_associativity = l2.ways_of_associativity (),
          .fully_associative = l2.fully_associative (),
        };
        m_size = 3;

        if (l3.size ())
          {
            m_caches[3] = {
              .level = 3,
              .type = x86_cache_type::UNIFIED,
              // [amd/vol3]: E.4.5  Function 8000_0006h—L2 Cache and TLB and L3 Cache Information.
              //
              // `l3.size()` actually provides bounds for the total size of L3
              // cache across the package, in terms of 512 KiB blocks:
              // l3.size() * 512 ≤ total size KiB < (l3.size() + 1) * 512
              // In practice, the total size is a multiple of 512 and this
              // reports the actual total size.
              .size_kb = 512 * l3.size (),
              .ways_of_associativity = l3.ways_of_associativity (),
              .fully_associative = l3.fully_associative (),
            };
            m_size = 4;
          }
      }
  }

  cpu_cache_info () = delete;

  iterator
  begin () const
  {
    return m_caches;
  }

  iterator
  end () const
  {
    return m_caches + m_size;
  }

  size_t
  size () const
  {
    return m_size;
  }

  bool
  empty () const
  {
    return m_size == 0;
  }

  // Returns information on the last-level cache.
  const cpu_cache_level_info &
  back () const
  {
    LX_DEBUG_ASSERT (m_size > 0);
    return m_caches[m_size - 1];
  }

private:
  // A split L1 and unified L2, L3, L4 caches makes five.
  static constexpr size_t MAX_NUM_CACHES = 5;

  // We templatize this so that we can supply either the Intel or AMD V2 cache
  // topology leaves (0x4 and 0x8000'001d, respectively), which are identically
  // laid out.
  template <template <uint32_t> class cache_topology_a, //
            template <uint32_t> class cache_topology_b, //
            template <uint32_t> class cache_topology_c, //
            typename MaximumLeaf,                       //
            typename CpuidIoProvider>
  bool
  try_v2_topology (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    if (!cpuid_supports<cache_topology_a<0>> (io))
      {
        return false;
      }

    for (size_t i = 0; i < MAX_NUM_CACHES; ++i, ++m_size)
      {
        const auto eax = read<cache_topology_a> (io, i);
        const auto ebx = read<cache_topology_b> (io, i);
        const auto ecx = read<cache_topology_c> (io, i);

        if (eax.cache_type () == x86_cache_type::NONE)
          {
            break;
          }
        const size_t size_bytes
            = (ebx.ways () + 1) * (ebx.physical_line_partitions () + 1)
              * (ebx.system_coherency_line_size () + 1) * (ecx.sets () + 1);
        m_caches[i] = {
          .level = eax.cache_level (),
          .type = eax.cache_type (),
          .size_kb = size_bytes / 1024,
          .number_of_sets = ecx.sets () + 1,
          .ways_of_associativity = ebx.ways () + 1,
          .fully_associative = eax.fully_associative () != 0,
          .share_id_shift
          = ceil_log2 (eax.max_sharing_logical_processors () + 1),
        };
      }
    // We expect at least split L1 caches and a L2 cache. If, for whatever reason,
    // less than expected was encoded, fall back to other means to populate
    // `caches`.
    return m_size >= 3;
  }

  // A shim to dynamically look up statically parametrized values.
  template <template <uint32_t> class cpuid_value_type, //
            typename CpuidIoProvider>
  static auto
  read (CpuidIoProvider &&io_arg, size_t n)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    switch (n)
      {
      case 0:
        return io.template read<cpuid_value_type<0>> ();
      case 1:
        return io.template read<cpuid_value_type<1>> ();
      case 2:
        return io.template read<cpuid_value_type<2>> ();
      case 3:
        return io.template read<cpuid_value_type<3>> ();
      case 4:
        return io.template read<cpuid_value_type<4>> ();
      default:
        static_assert (MAX_NUM_CACHES == 5);
        LX_DEBUG_ASSERT (n < MAX_NUM_CACHES);
        __builtin_unreachable ();
      }
  }

  static size_t
  ceil_log2 (size_t n)
  {
    return ktl::countr_zero (ktl::bit_ceil (n));
  }

  cpu_cache_level_info m_caches[MAX_NUM_CACHES];
  // Gives the actual number of `m_caches` on which we have information.
  size_t m_size = 0;
};

} // namespace arch

#endif // LIB_ARCH_X86_CACHE_H
