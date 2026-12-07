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
// Copyright 2023 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_PAGING_TRAITS_H
#define LIB_ARCH_X86_PAGING_TRAITS_H

#include <ktl/utility.h>
#include <inttypes.h>
#include <lib/arch/paging.h>
#include <lib/arch/x86/cpuid.h>
#include <lume/assert.h>

#include <ktl/array.h>
#include <stdint.h>
#include <ktl/optional.h>
#include <ktl/span.h>
#include <ktl/string_view.h>

#include <kbl/bits.h>
#include <lib/hwreg/bitfields.h>

#include "feature.h"

namespace arch
{

enum class x86_paging_level_count
{
  VALUE_4 = 4,
  VALUE_5 = 5,
};

// Associates a conventional string name with each x86 paging configuration.
constexpr x86_paging_level_count
x86_paging_level_count_from_string (ktl::string_view name)
{

  if (name == "4level"sv)
    {
      return x86_paging_level_count::VALUE_4;
    }
  if (name == "5level"sv)
    {
      return x86_paging_level_count::VALUE_5;
    }
  LX_PANIC ("Unknown x86 paging configuration name: %.*s",
            static_cast<int> (name.size ()), name.data ());
}

// [intel/vol3]: Table 4-2. Paging Structures in the Different Paging Modes
// [amd/vol2]: Figure 5-1. Virtual to Physical Address Translation — Long Mode
enum class x86_paging_level
{
  PML5_TABLE, // Page Map Level 5 Table
  PML4_TABLE, // Page Map Level 4 Table
  PAGE_DIRECTORY_POINTER_TABLE,
  PAGE_DIRECTORY,
  PAGE_TABLE,
};

//
// Implementations of the paging_traits API (defined in <lib/arch/paging.h>) for
// 4- and 5-level long mode x86 paging.
//

struct x86_paging_traits_base
{
  using level_type = x86_paging_level;

  template <x86_paging_level Level> class table_entry;

  // Memory configuration is not page-based for x86. Rather, it is managed
  // through the MTRR MSRs.
  struct memory_type
  {
  };

  // Captures the system state influencing x86 paging.
  struct system_state
  {
    template <class msr_io, class cpuid_io>
    static system_state
    create (msr_io &&msr_arg, cpuid_io &&cpuid_arg)
    {
      auto &&cpuid = ktl::forward<cpuid_io> (cpuid_arg);
      auto &&msr = ktl::forward<msr_io> (msr_arg);
      // NXE - the feature to mark pages as non-executable - should always be
      // supported.
      LX_DEBUG_ASSERT (x86_extended_feature_enable_register_msr::get ()
                           .read_from (&msr)
                           .nxe ());

      return { .page1gb
               = cpuid.template read<cpuid_amd_feature_flags_d> ().page1gb ()
                 == 1 };
    }

    // Whether 1GiB pages are supported.
    bool page1gb = false;
  };

  using paging_settings = internal::paging_settings<memory_type>;

  static constexpr ktl::array ALL_LEVELS = {
    x86_paging_level::PML5_TABLE,
    x86_paging_level::PML4_TABLE,
    x86_paging_level::PAGE_DIRECTORY_POINTER_TABLE,
    x86_paging_level::PAGE_DIRECTORY,
    x86_paging_level::PAGE_TABLE,
  };

  static constexpr unsigned int MAX_PHYSICAL_ADDRESS_SIZE = 52;

  static constexpr unsigned int TABLE_ALIGNMENT_LOG2 = 12;

  static constexpr unsigned int NUM_TABLE_ENTRIES_LOG2 = 9;

  static constexpr bool NON_TERMINAL_ACCESS_PERMISSIONS = true;

  static constexpr auto VIRTUAL_ADDRESS_EXTENSION
      = virtual_address_extension::CANONICAL;

  static constexpr bool EXECUTE_ONLY_ALLOWED = false;

  template <x86_paging_level Level>
  static constexpr bool
  level_can_be_terminal (const system_state &state)
  {
    if constexpr (Level == x86_paging_level::PML5_TABLE
                  || Level == x86_paging_level::PML4_TABLE)
      {
        return false;
      }
    else if constexpr (Level == x86_paging_level::PAGE_DIRECTORY_POINTER_TABLE)
      {
        return state.page1gb;
      }
    else
      {
        return true;
      }
  }
};

template <x86_paging_level_count Count>
struct x86_paging_traits : public x86_paging_traits_base
{
  static constexpr ktl::array ALL_LEVELS = {
    x86_paging_level::PML5_TABLE,
    x86_paging_level::PML4_TABLE,
    x86_paging_level::PAGE_DIRECTORY_POINTER_TABLE,
    x86_paging_level::PAGE_DIRECTORY,
    x86_paging_level::PAGE_TABLE,
  };

  static constexpr auto LEVELS
      = ktl::span{ ALL_LEVELS }.last (static_cast<size_t> (Count));
};

using x86_four_level_paging_traits
    = x86_paging_traits<x86_paging_level_count::VALUE_4>;
using x86_five_level_paging_traits
    = x86_paging_traits<x86_paging_level_count::VALUE_5>;

// [intel/vol3]: Figure 4-11. Formats of CR3 and Paging-Structure Entries with 4-Level Paging and
// 5-Level Paging
// [amd/vol2]: 5.3 Long-Mode Page Translation
//
// Represents a general x86 page table entry.
//
// Many of the operations below are dependent on whether the entry is terminal:
// if a constructed entry is intended to be terminal that should be set first.
template <x86_paging_level Level>
class x86_paging_traits_base::table_entry
    : public hwreg::register_base<x86_paging_traits_base::table_entry<Level>,
                                  uint64_t>
{
private:
  using self_type = x86_paging_traits_base::table_entry<Level>;

public:
  DEF_BIT (63, xd); // eXecute Disable (or NX - No eXecute - on AMD)

  // Bits [62:59] conditionally represent the PKE field; it is handled
  // manually below.

  DEF_RSVDZ_FIELD (58, 52);

  // Bits [51:12] conditionally represent the base address and PAT fields; they
  // are handled manually below.

  DEF_FIELD (11, 9, avl); // AVaiLable to software.
  DEF_BIT (8, g);         // Global

  // Bit 7 conditionally represents the PAT and PS fields; they are handled
  // manually below.

  DEF_BIT (6, d);   // Dirty
  DEF_BIT (5, a);   // Accessed
  DEF_BIT (4, pcd); // Page-level Cache Disable
  DEF_BIT (3, pwt); // Page-level Write-Through
  DEF_BIT (2, u_s); // User/Supervisor
  DEF_BIT (1, r_w); // Read/Write
  DEF_BIT (0, p);   // Present

  // "Page Size", available only for the PDPTE and PDE levels, indicates a
  // terminal entry.
  constexpr ktl::optional<bool>
  ps () const
  {
    if constexpr (PDPTE || PDE)
      {
        return ps_or_pat_7 ();
      }
    else
      {
        return {};
      }
  }

  // "Page Attribute Table", available only on terminal levels, indirectly
  // indicates the memory type used to reference the associated page.
  constexpr ktl::optional<bool>
  pat () const
  {
    if (!terminal ())
      {
        return {};
      }
    if constexpr (PTE)
      {
        return ps_or_pat_7 ();
      }
    else
      {
        return base_address_or_pat_12 ();
      }
  }

  // Sets the PAT bit, which is only valid on terminal levels.
  constexpr self_type &
  set_pat (bool pat)
  {
    LX_DEBUG_ASSERT (terminal ());
    if constexpr (PTE)
      {
        return set_ps_or_pat_7 (pat);
      }
    else
      {
        return set_base_address_or_pat_12 (pat);
      }
  }

  // "Protection KEy", available on terminal levels, may be used to control
  // access rights (when supported). (Also known as MPK - Memory Protection Key
  // - on AMD.)
  constexpr ktl::optional<unsigned int>
  pke () const
  {
    if (terminal ())
      {
        return pke_62_59 ();
      }
    return {};
  }

  // Sets the PKE, which is only valid for a terminal entry.
  constexpr self_type &
  set_pke (unsigned int pke)
  {
    LX_ASSERT (terminal ());
    return set_pke_62_59 (pke);
  }

  //
  // This implements the paging_traits::table_entry API defined in
  // <lib/arch/paging.h>.
  //

  constexpr bool
  present () const
  {
    return p ();
  }

  constexpr uint64_t
  address () const
  {
    uint64_t addr = base_address_51_13 ();
    if (!(terminal () && (PDE || PDPTE)))
      {
        addr |= base_address_or_pat_12 () << 12;
      }
    return addr;
  }

  constexpr bool
  terminal () const
  {
    if constexpr (PTE)
      {
        return true;
      }
    else if constexpr (PDPTE || PDE)
      {
        return *ps ();
      }
    else
      {
        return false;
      }
  }

  constexpr bool
  readable () const
  {
    return true;
  }
  constexpr bool
  writable () const
  {
    return r_w ();
  }
  constexpr bool
  executable () const
  {
    return !xd ();
  }
  constexpr bool
  user_accessible () const
  {
    return u_s ();
  }

  constexpr memory_type
  get_memory (const system_state &) const
  {
    return {};
  }

  constexpr bool
  accessed () const
  {
    return a ();
  }

  constexpr bool
  global () const
  {
    return terminal () ? g () : false;
  }

  constexpr self_type &
  set (const system_state &, const paging_settings &settings)
  {
    set_p (settings.present);
    if (!settings.present)
      {
        return *this;
      }

    if constexpr (PTE)
      {
        LX_DEBUG_ASSERT_MSG (settings.terminal,
                             "page table entries are always terminal");
      }
    else if constexpr (PDPTE || PDE)
      {
        set_ps_or_pat_7 (settings.terminal);
      }
    else
      {
        LX_DEBUG_ASSERT_MSG (!settings.terminal,
                             "PML4 and PML5 entries cannot be terminal");
      }

    const access_permissions &access = settings.access;
    LX_DEBUG_ASSERT (access.readable);
    set_r_w (access.writable)
        .set_xd (!access.executable)
        .set_u_s (access.user_accessible)
        .set_a (true)
        .set_d (true);

    LX_DEBUG_ASSERT_MSG (
        (kbl::extract_bits<63, 52, uint64_t> (settings.address) == 0),
        "%#" PRIx64, settings.address);
    if (terminal ())
      {
        if constexpr (PDPTE)
          {
            LX_DEBUG_ASSERT_MSG (
                (kbl::extract_bits<29, 13, uint64_t> (settings.address) == 0),
                "%#" PRIx64, settings.address);
          }
        else if constexpr (PDE)
          {
            LX_DEBUG_ASSERT_MSG (
                (kbl::extract_bits<20, 13, uint64_t> (settings.address) == 0),
                "%#" PRIx64, settings.address);
          }

        set_g (settings.global);
      }
    set_base_address_51_13 (
        kbl::extract_bits<51, 13, uint64_t> (settings.address) << 13);
    if (!(terminal () && (PDE || PDPTE)))
      {
        set_base_address_or_pat_12 ((settings.address & (1 << 12)) != 0);
      }
    return *this;
  }

private:
  static constexpr bool PTE = Level == x86_paging_level::PAGE_TABLE;
  static constexpr bool PDE = Level == x86_paging_level::PAGE_DIRECTORY;
  static constexpr bool PDPTE
      = Level == x86_paging_level::PAGE_DIRECTORY_POINTER_TABLE;

  DEF_FIELD (62, 59, pke_62_59);
  DEF_UNSHIFTED_FIELD (51, 13, base_address_51_13);
  DEF_BIT (12, base_address_or_pat_12);
  DEF_BIT (7, ps_or_pat_7);
};

template <x86_paging_level Level>
using x86_paging_structure = x86_paging_traits_base::table_entry<Level>;

} // namespace arch

#endif // LIB_ARCH_X86_PAGING_TRAITS_H
