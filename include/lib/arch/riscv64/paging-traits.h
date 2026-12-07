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

#ifndef LIB_ARCH_RISCV64_PAGING_TRAITS_H
#define LIB_ARCH_RISCV64_PAGING_TRAITS_H

#include <inttypes.h>
#include <lib/arch/paging.h>
#include <lib/arch/sysreg.h>
#include <lume/assert.h>

#include <ktl/array.h>
#include <stdint.h>
#include <ktl/span.h>
#include <ktl/string_view.h>

#include <kbl/bits.h>
#include <lib/hwreg/bitfields.h>

namespace arch
{

struct riscv_satp : public sys_reg_base<riscv_satp, uint64_t>
{
  enum class mode_type : uint8_t
  {
    BARE = 0, // No translation or protection.
    // 1-7 are reserved for standard use.
    SV39 = 8,
    SV48 = 9,
    SV57 = 10,
    SV64 = 11,
    // 12-13 are reserved for standard use.
    // 14-15 are reserved for custom use.
  };

  riscv_satp &
  set_bare_mode ()
  {
    // Apart from mode::BARE, all other fields must be zeroed out.
    return set_reg_value (0);
  }

  uint64_t
  root_address () const
  {
    return ppn () << 12;
  }

  riscv_satp &
  set_root_address (uint64_t addr)
  {
    LX_DEBUG_ASSERT ((kbl::extract_bits<11, 0, uint64_t> (addr) == 0));
    return set_ppn (addr >> 12);
  }

  DEF_ENUM_FIELD (mode_type, 63, 60, mode);
  DEF_FIELD (59, 44, asid);
  DEF_FIELD (43, 0, ppn);
};
ARCH_RISCV64_SYSREG (riscv_satp, "satp");

// Associates a conventional string name with each riscv64 paging configuration.
constexpr riscv_satp::mode_type
riscv_satp_mode_from_string (ktl::string_view name)
{

  if (name == "sv39"sv)
    {
      return riscv_satp::mode_type::SV39;
    }
  if (name == "sv48"sv)
    {
      return riscv_satp::mode_type::SV48;
    }
  if (name == "sv57"sv)
    {
      return riscv_satp::mode_type::SV57;
    }
  if (name == "sv64"sv)
    {
      return riscv_satp::mode_type::SV64;
    }
  LX_PANIC ("Unknown riscv64 paging configuration name: %.*s",
            static_cast<int> (name.size ()), name.data ());
}

enum class riscv_paging_level
{
  VALUE_4 = 4,
  VALUE_3 = 3,
  VALUE_2 = 2,
  VALUE_1 = 1,
  VALUE_0 = 0,
};

// When the Svpbmt extension is available, a page table entry's pbmt field
// determines the physical memory type being accessed.  Without that extension,
// those bits must be all zero, which is also the PMA type (meaning the memory
// type is controlled by the Physical Memory Attributes specification instead).
enum class riscv_memory_type
{
  PMA = 0, // None
  NC = 1,  // Non-cacheable, idempotent, weakly-ordered (RVWMO), main memory
  IO = 2, // Non-cacheable, non-idempotent, strongly-ordered (I/O ordering), I/O
};

//
// Implementations of the paging_traits API (defined in <lib/arch/paging.h>) for
// RISC-V.
//

struct riscv_paging_traits_base
{
  using level_type = riscv_paging_level;

  template <riscv_paging_level Level> class table_entry;

  using memory_type = riscv_memory_type;

  static constexpr memory_type DEFAULT_MEMORY = riscv_memory_type::PMA;

  struct system_state
  {
  };

  using paging_settings
      = internal::paging_settings<memory_type, DEFAULT_MEMORY>;

  static constexpr ktl::array ALL_LEVELS = {
    riscv_paging_level::VALUE_4, riscv_paging_level::VALUE_3,
    riscv_paging_level::VALUE_2, riscv_paging_level::VALUE_1,
    riscv_paging_level::VALUE_0,
  };

  static constexpr unsigned int MAX_PHYSICAL_ADDRESS_SIZE = 57;

  static constexpr unsigned int TABLE_ALIGNMENT_LOG2 = 12;

  static constexpr unsigned int NUM_TABLE_ENTRIES_LOG2 = 9;

  static constexpr bool NON_TERMINAL_ACCESS_PERMISSIONS = false;

  static constexpr auto VIRTUAL_ADDRESS_EXTENSION
      = virtual_address_extension::CANONICAL;

  static constexpr bool EXECUTE_ONLY_ALLOWED = true;

  template <riscv_paging_level Level>
  static constexpr bool
  level_can_be_terminal (const system_state &)
  {
    return true;
  }
};

template <riscv_satp::mode_type mode>
struct riscv_paging_traits : public riscv_paging_traits_base
{
  static_assert (mode != riscv_satp::mode_type::BARE,
                 "bare means the absence of paging");
  static_assert (mode != riscv_satp::mode_type::SV64, "sv64 is not supported");

  static constexpr auto MODE = mode;

  static constexpr size_t NUMBER_OF_LEVELS = [] ()
    {
      switch (mode)
        {
        case riscv_satp::mode_type::SV39:
          return 3;
        case riscv_satp::mode_type::SV48:
          return 4;
        case riscv_satp::mode_type::SV57:
          return 5;
        default:
          __builtin_unreachable ();
        }
    }();

  static constexpr auto LEVELS
      = ktl::span{ ALL_LEVELS }.last (NUMBER_OF_LEVELS);
};

using riscv_sv39_paging_traits
    = riscv_paging_traits<riscv_satp::mode_type::SV39>;
using riscv_sv48_paging_traits
    = riscv_paging_traits<riscv_satp::mode_type::SV48>;
using riscv_sv57_paging_traits
    = riscv_paging_traits<riscv_satp::mode_type::SV57>;

template <riscv_paging_level Level>
class riscv_paging_traits_base::table_entry
    : public hwreg::register_base<riscv_paging_traits_base::table_entry<Level>,
                                  uint64_t>
{
private:
  using self_type = riscv_paging_traits_base::table_entry<Level>;

public:
  // When the Svnapot extension is available, setting the N bit means that
  // this PTE is part of a larger Naturally Aligned Power-of-2 (NAPOT) range.
  // The low bits of PPN indicate what power of 2 is the actual granularity of
  // range.  The hardware is free to assume that all the PTEs for the whole
  // range all have the N bit set and the access control bits (5..0) set the
  // same, so it can use a single TLB entry to represent the multiple PTEs in
  // the whole NAPOT range.
  DEF_BIT (63, n); // RES0 without Svnapot extension

  // These bits are always RES0 in non-leaf PTEs.  When the Svpbmt extension
  // is available, in leaf PTEs they set the type of physical memory access.
  DEF_ENUM_FIELD (memory_type, 62, 61, pbmt); // RES0 without Svpbmt extension

  // Bits [60: 54] are reserved.

  // In an entry acting as the last level the physical address must have the
  // same alignment as the virtual address: 4KiB, 2MiB, 1GiB, or 512GiB.  The
  // low 12 bits that must always be zero aren't stored in the PTE.
  DEF_FIELD (53, 10, ppn); // Physical Page Number

  // These bits are available for software use. The hardware ignores them.
  DEF_FIELD (9, 8, rsw);

  DEF_BIT (7, d); // Dirty
  DEF_BIT (6, a); // Accessed
  DEF_BIT (5, g); // Global
  DEF_BIT (4, u); // U mode access (also S mode access when sstatus.SUM clear)

  // --- (XWR all clear) means the PPN is a next-level page table.
  // -W- and XW- (R clear) are reserved for future use.
  // All other combinations have their natural meanings.
  DEF_BIT (3, x); // eXecutable
  DEF_BIT (2, w); // Writable
  DEF_BIT (1, r); // Readable

  // If V is clear, then hardware ignores all other bits and they can be used
  // for software purposes.
  DEF_BIT (0, v); // Valid

  //
  // This implements the paging_traits::table_entry API defined in
  // <lib/arch/paging.h>.
  //

  constexpr bool
  present () const
  {
    return v ();
  }

  constexpr uint64_t
  address () const
  {
    return ppn () << 12;
  }

  constexpr bool
  terminal () const
  {
    return r () || x ();
  }

  constexpr bool
  readable () const
  {
    return terminal () ? r () : true;
  }
  constexpr bool
  writable () const
  {
    return terminal () ? w () : true;
  }
  constexpr bool
  executable () const
  {
    return terminal () ? x () : true;
  }
  constexpr bool
  user_accessible () const
  {
    return terminal () ? u () : true;
  }

  constexpr riscv_memory_type
  get_memory (const system_state &) const
  {
    return pbmt ();
  }

  constexpr bool
  accessed () const
  {
    return terminal () ? a () : false;
  }

  constexpr bool
  global () const
  {
    return terminal () ? g () : false;
  }

  constexpr self_type &
  set (const system_state &, const paging_settings &settings)
  {
    set_v (settings.present);
    if (!settings.present)
      {
        return *this;
      }

    const access_permissions &access = settings.access;
    if (settings.terminal)
      {
        LX_DEBUG_ASSERT (access.readable || !access.writable);
        set_r (access.readable)
            .set_w (access.writable)
            .set_x (access.executable)
            .set_u (access.user_accessible)
            .set_pbmt (settings.memory)
            .set_a (true)
            .set_d (access.writable)
            .set_g (settings.global);
      }
    else
      {
        // Since access permissions cannot be applied to non-terminal levels to
        // constrain later ones, the provided permissions here are expected to be
        // maximally permissive.
        LX_DEBUG_ASSERT (access.readable);
        LX_DEBUG_ASSERT (access.writable);
        LX_DEBUG_ASSERT (access.executable);
        LX_DEBUG_ASSERT (access.user_accessible);

        // Intermediate levels must have the access permission bits cleared.
        set_r (false).set_w (false).set_x (false).set_u (false);
      }

    if (terminal ())
      {
        constexpr unsigned int alignment_log2
            = 12 + 9 * static_cast<unsigned int> (Level);
        LX_DEBUG_ASSERT_MSG (
            (kbl::extract_bits<alignment_log2 - 1, 0, uint64_t> (
                 settings.address)
             == 0),
            "level %u page address %#" PRIx64
            " expected to have an alignment of %#" PRIx64,
            static_cast<unsigned int> (Level), settings.address,
            (uint64_t{ 1 } << alignment_log2));
      }
    else
      {
        LX_DEBUG_ASSERT_MSG (
            (kbl::extract_bits<11, 0, uint64_t> (settings.address) == 0),
            "page table address %#" PRIx64 "expected to be 4KiB-aligned",
            settings.address);
      }
    LX_DEBUG_ASSERT (
        (kbl::extract_bits<63, MAX_PHYSICAL_ADDRESS_SIZE, uint64_t> (
             settings.address)
         == 0));
    return set_ppn (settings.address >> 12);
  }
};

template <riscv_paging_level Level>
using riscv_page_table_entry = riscv_paging_traits_base::table_entry<Level>;

} // namespace arch

#endif // LIB_ARCH_RISCV64_PAGING_TRAITS_H
