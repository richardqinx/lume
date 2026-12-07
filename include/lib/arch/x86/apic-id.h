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

#ifndef LIB_ARCH_X86_APIC_ID_H
#define LIB_ARCH_X86_APIC_ID_H

#include <ktl/utility.h>
#include <lib/arch/x86/cpuid.h>

#include <ktl/bit.h>
#include <ktl/algorithm.h>

namespace arch
{

// Returns the APIC ID - x2APIC if supported - associated with the logical
// processor in turn associated with the provided CpuidIoProvider.
template <typename CpuidIoProvider>
inline uint32_t
get_apic_id (CpuidIoProvider &&io_arg)
{
  auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
  using level_type = cpuid_topology_enumeration_c::topology_level_type;

  // [intel/vol3]: 8.9.2  Hierarchical Mapping of CPUID Extended Topology Leaf.
  //
  // For extended topology enumeration, if the first level does not encode the
  // "SMT" level (a spec'ed expecation), then we assume the associated leaves
  // to be invalid.
  if (cpuid_supports<cpuid_v2_topology_enumeration_a<0>> (io)
      && io.template read<cpuid_v2_topology_enumeration_c<0>> ().level_type ()
             == level_type::SMT)
    {
      return io.template read<cpuid_v2_topology_enumeration_d<0>> ()
          .x2apic_id ();
    }
  if (cpuid_supports<cpuid_v1_topology_enumeration_a<0>> (io)
      && io.template read<cpuid_v1_topology_enumeration_c<0>> ().level_type ()
             == level_type::SMT)
    {
      return io.template read<cpuid_v1_topology_enumeration_d<0>> ()
          .x2apic_id ();
    }

  if (cpuid_supports<cpuid_extended_apic_id> (io))
    {
      return io.template read<cpuid_extended_apic_id> ().x2apic_id ();
    }

  return io.template read<cpuid_processor_info> ().initial_apic_id ();
}

// apic_id_decoder is a utility for extracting particular topological level
// IDs from an (x2)APIC ID.
//
// In full generality, an APIC ID might decompose as follows:
//
// [intel/vol3]: Figure 8-5.  Generalized Seven Level Interpretation of the APIC ID.
// -----------------------------------------------------------------------------
// | CLUSTER ID | PACKAGE ID | DIE ID | TILE ID | MODULE ID | CORE ID | SMT ID |
// -----------------------------------------------------------------------------
//
// where the full ID width is 32-bit (if x2APIC) or 8-bit.
//
// This, however, is higher fidelity than we are able to make use of. Since
// CLUSTER ID and PACKAGE_ID are not directly enumerable from CPUID, we elide
// the two IDs into a single PACKAGE ID, defined as the rest of the ID above
// DIE. Moreover, the system currently has no use for enumerating tiles and
// modules directly (which is also a practice that AMD does not do): we elide
// the TILE and MODULE IDs into DIE ID alone. Accordingly, apic_id_decoder
// partitions up the APIC address space as
// ------------------------------------------
// | PACKAGE ID | DIE ID | CORE ID | SMT ID |
// ------------------------------------------
class apic_id_decoder
{
public:
  template <typename CpuidIoProvider,
            // To avoid precedence over copy and move constructors.
            typename = ktl::enable_if_t<
                !ktl::is_same_v<CpuidIoProvider, apic_id_decoder>>>
  explicit apic_id_decoder (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    // [intel/vol3]: Example 8-21.  Support Routines for Identifying Package,
    // Core and Logical Processors from 8-bit Initial APIC ID.
    // [amd/vol3]: E.5.1  Legacy Method.
    //
    // When HTT ("Hyper-Threading Technology") is not advertised, the package
    // contains a single logical processor. This is counter-intuitive, but
    // Intel cores that do not actually have SMT available may still present
    // HTT == 1; moreover, in the case of AMD, HTT means "either that there is
    // more than one thread per core or more than one core per compute unit".
    if (!io.template read<cpuid_feature_flags_d> ().htt ())
      {
        return;
      }

    // First try the extended topology leaves, which may work with older AMD
    // models. The "V2" leaf 0x1f is preferred - if available - to the "V1"
    // leaf 0xb.
    if (try_extended_topology<cpuid_v2_topology_enumeration_a,
                              cpuid_v2_topology_enumeration_c> (io)
        || try_extended_topology<cpuid_v1_topology_enumeration_a,
                                 cpuid_v1_topology_enumeration_c> (io))
      {
        // The DIE level might not have been explicitly enumerated. If it does
        // not seem so, redefine the cumulatve die-and-below ID width to be the
        // rounded binary order of the maximum number of addressable logical
        // processors per package, which should always coincide in general.
        if (m_die_id_cumulative_width == m_core_id_cumulative_width)
          {
            m_die_id_cumulative_width
                = ceil_log2 (max_num_logical_processors (io));
          }
        return;
      }

    // Maximum per package, that is.
    size_t max_logical_processors = max_num_logical_processors (io);
    size_t max_cores = 1;
    size_t max_dies = 1;
    auto finalize = [&] ()
      {
        if (!(max_logical_processors >= max_cores && max_cores >= max_dies
              && max_dies > 0))
          {
            return;
          }

        m_smt_id_width = ceil_log2 (max_logical_processors / max_cores);
        m_core_id_cumulative_width
            = ceil_log2 (max_cores / max_dies) + m_smt_id_width;
        m_die_id_cumulative_width = ceil_log2 (max_logical_processors);
      };

    // [intel/vol3]: Example 8-21.  Support Routines for Identifying
    // Package, Core and Logical Processors from 8-bit Initial APIC ID.
    if (cpuid_supports<cpuid_intel_cache_topology_a<0>> (io))
      {
        const auto zeroth_cache_topology
            = io.template read<cpuid_intel_cache_topology_a<0>> ();
        if (zeroth_cache_topology.cache_type () != x86_cache_type::NONE)
          {
            // The field encodes one less than the real count.
            max_cores = zeroth_cache_topology.max_cores () + 1;
            finalize ();
            return;
          }
      }

    // Unfortunately, the AMD spec does not give a general way of
    // determining the maximum number of addressable cores and dies per
    // package, respectively. If leaf 0x8000'001e is supported (which
    // requires the topology extension feature to be advertised), then we
    // can give best-effort guesses of these quanities based on the actual
    // counts of dies per package and logical processors per core.
    if (cpuid_supports<cpuid_compute_unit_info> (io))
      {
        // We translate "compute unit" and "node" here as core and die,
        // respectively.
        max_dies
            = io.template read<cpuid_node_info> ().nodes_per_package () + 1;
        const size_t threads_per_core
            = io.template read<cpuid_compute_unit_info> ()
                  .threads_per_compute_unit ()
              + 1;
        max_cores = max_logical_processors / threads_per_core;
      }
    finalize ();
  }

  apic_id_decoder () = delete;

  uint32_t
  smt_id (uint32_t apic_id) const
  {
    return apic_id & to_mask (m_smt_id_width);
  }

  uint32_t
  core_id (uint32_t apic_id) const
  {
    return (apic_id & to_mask (m_core_id_cumulative_width)) >> m_smt_id_width;
  }

  uint32_t
  die_id (uint32_t apic_id) const
  {
    return (apic_id & to_mask (m_die_id_cumulative_width))
           >> m_core_id_cumulative_width;
  }

  uint32_t
  package_id (uint32_t apic_id) const
  {
    return apic_id >> m_die_id_cumulative_width;
  }

private:
  using topology_level_type
      = cpuid_topology_enumeration_c::topology_level_type;

  static constexpr size_t MAX_TOPOLOGY_LEVEL
      = static_cast<size_t> (topology_level_type::DIE);

  // [intel/vol3]: Example 8-18.  Support Routines for Identifying Package,
  // Die, Core and Logical Processors from 32-bit x2APIC ID.
  //
  // Attempts to perform Intel's extended topology enumeration routine and
  // returns whether the attempt was successful. We templatize this so that we
  // can supply the CPUID value types of either V1 and V2 leaves (0x1f and 0xb,
  // respectively), which are identically laid out.
  template <template <uint32_t> class topology_enumeration_a,
            template <uint32_t> class topology_enumeration_c, //
            typename CpuidIoProvider>
  bool
  try_extended_topology (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    if (!cpuid_supports<topology_enumeration_a<0>> (io))
      {
        return false;
      }

    for (size_t i = 0; i < MAX_TOPOLOGY_LEVEL; ++i)
      {
        const auto eax = read<topology_enumeration_a> (io, i);
        const auto ecx = read<topology_enumeration_c> (io, i);

        // The above reference explains that SMT is expected to be the first
        // level.
        const auto level_type = ecx.level_type ();
        if (i == 0 && level_type != topology_level_type::SMT)
          {
            return false;
          }
        const auto shift = eax.next_level_apic_id_shift ();
        switch (level_type)
          {
          case topology_level_type::INVALID:
            return true; // Signals the end of iteration.
          case topology_level_type::SMT:
            m_smt_id_width = shift;
            m_core_id_cumulative_width = shift;
            m_die_id_cumulative_width = shift;
            break;
          case topology_level_type::CORE:
            m_core_id_cumulative_width = shift;
            m_die_id_cumulative_width = shift;
            break;
          // See class documentation regarding the elision of MODULE and TILE.
          case topology_level_type::MODULE:
          case topology_level_type::TILE:
          case topology_level_type::DIE:
            m_die_id_cumulative_width = shift;
            break;
          }
      }

    // Something went wrong; iteration should have finished in hitting on a
    // INVALID level.
    return false;
  }

  // A shim to dynamically look up statically parametrized values.
  template <template <uint32_t> class topology_enumeration,
            typename CpuidIoProvider>
  static auto
  read (CpuidIoProvider &&io_arg, size_t n)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    switch (n)
      {
      case 0:
        return io.template read<topology_enumeration<0>> ();
      case 1:
        return io.template read<topology_enumeration<1>> ();
      case 2:
        return io.template read<topology_enumeration<2>> ();
      case 3:
        return io.template read<topology_enumeration<3>> ();
      case 4:
        return io.template read<topology_enumeration<4>> ();
      case 5:
        return io.template read<topology_enumeration<5>> ();
      default:
        static_assert (MAX_TOPOLOGY_LEVEL == 5);
        LX_DEBUG_ASSERT (n <= MAX_TOPOLOGY_LEVEL);
        __builtin_unreachable ();
      }
  }

  // Returns the maximum addressible number of logical processors per package.
  // Both Intel and AMD spec ways to determine this quantity.
  template <typename CpuidIoProvider>
  size_t
  max_num_logical_processors (CpuidIoProvider &&io_arg)
  {
    auto &&io = ktl::forward<CpuidIoProvider> (io_arg);
    // The Intel max.
    size_t max
        = io.template read<cpuid_processor_info> ().max_logical_processors ();

    // The AMD max. For AMD hardware, the quantity above gives the actual count
    // of logical processors instead of the maximum number of addressible ones.
    if (cpuid_supports<cpuid_extended_size_info> (io))
      {
        // [amd/vol3]: E.5.2  Extended Method.
        const auto size_ids = io.template read<cpuid_extended_size_info> ();
        const size_t amd_max = size_ids.apic_id_size ()
                                   ? (1 << size_ids.apic_id_size ())
                                   : size_ids.nc () + 1;
        max = ktl::max (amd_max, max);
      }
    return max;
  }

  static size_t
  ceil_log2 (size_t n)
  {
    return ktl::countr_zero (ktl::bit_ceil (n));
  }

  static uint32_t
  to_mask (size_t width)
  {
    return ~(uint32_t{ 0xffffffff } << width);
  }

  size_t m_smt_id_width = 0;
  // CORE ID width + SMT ID width.
  size_t m_core_id_cumulative_width = 0;
  // DIE ID width + CORE ID width + SMT ID width.
  size_t m_die_id_cumulative_width = 0;
};

} // namespace arch

#endif // LIB_ARCH_X86_APIC_ID_H
