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
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_PAGING_H
#define LIB_ARCH_PAGING_H

#include <inttypes.h>
#include <kbl/result.h>
#include <lume/assert.h>

#include <ktl/algorithm.h>
#include <ktl/array.h>
#include <stddef.h>
#include <stdint.h>
#include <ktl/iterator.h>
#include <ktl/limits.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

#include <kbl/bits.h>
#include <lib/hwreg/bitfields.h>

namespace arch
{

/// Settings relating to the access permissions of a page or pages that map
/// through an entry.
struct access_permissions
{
  bool readable = false;
  bool writable = false;
  bool executable = false;
  bool user_accessible = false;
};

namespace internal
{

template <typename T,
          typename = ktl::enable_if_t<ktl::is_default_constructible_v<T>>>
inline constexpr T DEFAULT_CONSTRUCTED_VALUE = {};

// See example_paging_traits::paging_settings below.
template <typename memory_type,
          auto &DefaultMemoryValue = DEFAULT_CONSTRUCTED_VALUE<memory_type>>
struct paging_settings
{
  static constexpr memory_type DEFAULT_MEMORY = DefaultMemoryValue;

  uint64_t address = 0u;
  bool present = false;
  bool terminal = false;
  access_permissions access;
  memory_type memory = DefaultMemoryValue;
  bool global = false;
};

// See paging<paging_traits>::memory_type below.
template <typename memory_type,
          auto &DefaultMemoryValue = DEFAULT_CONSTRUCTED_VALUE<memory_type>>
struct map_settings
{
  access_permissions access;
  memory_type memory = DefaultMemoryValue;
  bool global = false;
};

} // namespace internal

/// Parameterizes the unaddressable bits of a virtual address.
enum class virtual_address_extension
{
  /// Sign-extended (commonly referred to as "canonical"): each unaddressable
  /// bit must match the highest addressable bit.
  ///
  /// Conventionally used in paging schemes that configure the upper and lower
  /// spaces together: the subspace that is sign-extended as 0 represents the
  /// lower, while the subspace that is sign-extended as 1 represents the upper.
  CANONICAL,

  /// All unaddressable bits are 0.
  ///
  /// Conventionally used for describing the lower address space in paging
  /// schemes that configure the upper and lower spaces separately.
  VALUE_0,

  /// All unaddressable bits are 1.
  ///
  /// Conventionally used for describing the upper address space in paging
  /// schemes that configure the upper and lower spaces separately.
  VALUE_1,
};

/// example_paging_traits defines the "paging_traits" API, being a coded examplar
/// intended for documentation purposes only. Parameterizing the creation of
/// virtual memory spaces, the traits are used to abstract away finicky paging
/// business logic across that differs across CPU architectures (or IOMMU
/// translation schemes). The resulting uniform API can than be used for a
/// generic approach to address translation and page mapping.
struct example_paging_traits
{
  /// An enum or integral type describing the levels of paging. Rather than
  /// mandate that this be an integral type, we leave room for the enum to
  /// support the use of context-specific names for each level. This is done
  /// for two reasons:
  ///
  ///   * Some architectures do not label their paging levels with numbers
  ///     (e.g., x86's "page directory pointer table"), so allowing for the use
  ///     of more recognizable names aids in readability (especially when it
  ///     comes to cross-referencing with the manual);
  ///
  ///   * Architectures that do label levels with numbers have inconsistent
  ///     conventions: for example, ARM paging levels range from -1 up to 3,
  ///     while RISC-V's range from 4 down to 0.
  ///
  enum class level_type
  {
    EXAMPLE_LEVEL
  };

  /// A type describing 'memory' configuration (both RAM and MMIO). This might
  /// encode cache coherence policy or similar architecture-specific details.
  struct memory_type
  {
  };

  /// Captures runtime system information that feeds into translation or
  /// mapping considerations. The construction of this information is
  /// context-dependent and so is left to the user of the API.
  ///
  /// system_state is expected to be default-constructible.
  struct system_state
  {
  };

  /// paging_settings should be a class with the following public fields,
  /// corresponding to table_entry's accessors below:
  /// *  bool present;
  /// *  bool terminal;
  /// *  uint64_t address;
  /// *  access_permissions access;
  /// *  memory_type memory;
  ///
  /// Further, paging_settings should define a default memory type value in the
  /// form of
  /// *  static constexpr memory_type DEFAULT_MEMORY;
  ///
  /// This abstraction allows traits to define their own default settings.
  ///
  /// paging_settings must be default-constructible.
  ///
  /// internal::paging_settings may be instantiated to satisfy these
  /// requirements.
  using paging_settings = internal::paging_settings<memory_type>;

  /// The register type representing a page table entry at a given level. It
  /// must meet the defined API below.
  ///
  /// The underlying value type must be the same across all levels.
  template <level_type Level>
  struct table_entry
      : public hwreg::register_base<table_entry<Level>, uint64_t>
  {
    /// Whether the entry is present to the hardware.
    ///
    /// The reading of an entry's settings while in the 'not present' state is
    /// permitted, 'presence (to the hardware)' being regarding as orthogonal
    /// in this case. It is assumed that `value_type{0}` is in the 'not present'
    /// state.
    constexpr bool
    present () const
    {
      return false;
    }

    /// Whether the entry is terminal and points to the ultimate, physical page
    /// (or block).
    constexpr bool
    terminal () const
    {
      return false;
    }

    /// Gives the physical address of the table at the next level or that of
    /// the ultimate, physical page (or block) if the entry is terminal.
    ///
    /// TODO(https://fxbug.dev/42079764): document required alignment.
    constexpr uint64_t
    address () const
    {
      return 0;
    }

    /// If the entry is terminal, these accessors give the access permissions
    /// of the associated page (or block); if non-terminal, a false permission
    /// flag here means that the flag is ignored in the entries at later
    /// levels. In particular, that means that if the entry is non-terminal and
    /// `!Traits::NON_TERMINAL_ACCESS_PERMISSIONS` then these accessors are
    /// expected return identically true.
    ///
    /// In the case of readability, writability, and executability, these
    /// permissions constrain how the *supervisor* may access associated pages.
    /// These permissions do not a priori indicate how usermode may access them
    /// when `user_accessible()` is true; rather, the latter only indicates
    /// usermode may access them in some fashion.
    constexpr bool
    readable () const
    {
      return false;
    }
    constexpr bool
    writable () const
    {
      return false;
    }
    constexpr bool
    executable () const
    {
      return false;
    }
    constexpr bool
    user_accessible () const
    {
      return false;
    }

    /// If terminal, whether the associated page was read from, written to, or
    /// executed. If non-terminal, this *may* for certain implementations
    /// indicate whether a page that maps through this entry was similarly
    /// accessed; otherwise, this is expected to return false.
    ///
    /// Hardware may often be configured so as to manage this bit
    /// automatically - but otherwise software must do so and contend with
    /// access faults when unset.
    constexpr bool
    accessed () const
    {
      return false;
    }

    /// If terminal, whether the associated page is 'global'. A page being
    /// designated as such prevents its TLB entries from being affected by
    /// normal TLB invalidations. This is useful in the case of mappings that
    /// are expected to exist within different page table trees being switched
    /// between. If non-terminal, this is expected to return false.
    constexpr bool
    global () const
    {
      return false;
    }

    /// Returns the memory type of the associated page, which may require
    /// access to system state to decode.
    ///
    /// This method may only be called on a terminal entry.
    constexpr memory_type
    get_memory (const system_state &) const
    {
      LX_DEBUG_ASSERT (terminal ());
      return paging_settings::DEFAULT_MEMORY;
    }

    /// (Re)populates an entry as new. This is done in one go as there can be
    /// interdependicies among the different aspects of entry state: these
    /// could not otherwise be captured by individual setters with an
    /// unconstrained relative call order. (For example, the setting of address
    /// could be sensitive to whether the entry is terminal.)
    ///
    /// If `settings.present` is false, all other settings should be ignored.
    ///
    /// Once a setting is applied, the corresponding getter should return
    /// reflect that identically.
    ///
    /// If `settings.terminal` is true, then it is the responsibility of the
    /// user to check that the provided access permissions are valid (e.g.,
    /// in consultation with Traits::EXECUTE_ONLY_ALLOWED) before making this
    /// call; otherwise if `!Traits::NON_TERMINAL_ACCESS_PERMISSIONS` then the
    /// provided access permissions are expected to be maximally permissive.
    ///
    /// Where the qualifiers make sense (which is implementation-specific), a
    /// call to set() will result in a present entry being updated as accessed.
    /// There is no case in which we would want to create a new
    /// entry but not mark it as such. If hardware is managing these bits, then
    /// there is no penalty to doing so; if software-managed, then we avoid an
    /// unnecessary trap that we would only handle later on to set these bits.
    /// Similarly, if an entry is set() as writable, then it should reflect as
    /// 'dirty' when that makes sense.
    constexpr table_entry &
    set (const system_state &, const paging_settings &)
    {
      return *this;
    }
  };

  /// The maximum number of addressable physical address bits permitted by the
  /// hardware.
  static constexpr unsigned int MAX_PHYSICAL_ADDRESS_SIZE = 64;

  /// The ordered, sequence of paging levels. This is expected to be a
  /// indexable, constexpr container of level_type; in practice this is a
  /// ktl::array, or a ktl::span over one.
  static constexpr ktl::array LEVELS = { level_type::EXAMPLE_LEVEL };

  /// The required log2 alignment of each page table's physical address.
  static constexpr unsigned int TABLE_ALIGNMENT_LOG2 = 0;

  /// The log2 number of page table entries for a given level, currently
  // assumed to be the same across all levels.
  static constexpr unsigned int NUM_TABLE_ENTRIES_LOG2 = 1;

  /// Whether the hardware permits execute-only mappings.
  static constexpr bool EXECUTE_ONLY_ALLOWED = false;

  /// Whether access permissions may be set on non-terminal entries so as to
  /// narrow access for later levels. If false, then access permissions are
  /// only applicable to terminal entries - and those provided to
  /// `table_entry<Level>::set()` for non-terminal entries must be maximally
  /// permissive.
  static constexpr bool NON_TERMINAL_ACCESS_PERMISSIONS = false;

  /// Parameterizes the unaddressable virtual address space bits.
  static constexpr auto VIRTUAL_ADDRESS_EXTENSION
      = virtual_address_extension::CANONICAL;

  /// Whether the given level can generally feature terminal entries.
  template <level_type Level>
  static bool
  level_can_be_terminal (const system_state &)
  {
    return false;
  }
};

/// A range of (zero-indexed) bits within a virtual address.
struct virtual_address_bit_range
{
  unsigned int high, low;
};

/// The page information associated with a given virtual address, returned by
/// Paging's Query API below.
struct paging_query_result
{
  struct page_info
  {
    uint64_t paddr = 0;
    uint64_t size = 0;
  };

  /// The physical address to which the associated virtual address is mapped.
  uint64_t paddr = 0;

  /// The page in which the associated virtual address is mapped.
  page_info page;

  /// The access permissions of the associated page.
  access_permissions access;
};

/// A mapping error, returned by the mapping utilities below.
struct map_error
{
  enum class error_type
  {
    /// An unknown error, given to a default-constructed error.
    UNKNOWN,

    /// The allocation of a page table was unsuccessful.
    ALLOCATION_FAILURE,

    /// An attempt was made to map a previously-mapped virtual address.
    ALREADY_MAPPED,
  };

  /// The physical address of at which the error occurred.
  uint64_t paddr = 0;

  /// The virtual address for the map attempt.
  uint64_t vaddr = 0;

  error_type type = error_type::UNKNOWN;
};

constexpr ktl::string_view
to_string (map_error::error_type type)
{

  switch (type)
    {
    case map_error::error_type::ALLOCATION_FAILURE:
      return "allocation failure"sv;
    case map_error::error_type::ALREADY_MAPPED:
      return "virtual address is already mapped"sv;
    case map_error::error_type::UNKNOWN:
      return "unknown error"sv;
    }
  __builtin_unreachable ();
}

/// Paging provides paging-related operations for a given a set of paging
/// traits.
template <class paging_traits> class paging : public paging_traits
{
public:
  using typename paging_traits::level_type;
  static_assert (ktl::is_enum_v<level_type> || ktl::is_integral_v<level_type>);

  template <level_type Level>
  using table_entry = typename paging_traits::template table_entry<Level>;

  using typename paging_traits::memory_type;

  using typename paging_traits::paging_settings;
  static_assert (ktl::is_default_constructible_v<paging_settings>);

  using typename paging_traits::system_state;
  static_assert (ktl::is_default_constructible_v<system_state>);

  /// The settings to apply to each page mapped in the context of the mapping
  /// utilities below.
  using map_settings
      = internal::map_settings<memory_type, paging_settings::DEFAULT_MEMORY>;

  using paging_traits::LEVELS;
  static_assert (LEVELS.size () > 0);

  using paging_traits::MAX_PHYSICAL_ADDRESS_SIZE;
  static_assert (MAX_PHYSICAL_ADDRESS_SIZE > 0);
  static_assert (MAX_PHYSICAL_ADDRESS_SIZE <= 64);

  /// The maximum supported physical address.
  static constexpr uint64_t MAX_PHYSICAL_ADDRESS = [] ()
    {
      if constexpr (MAX_PHYSICAL_ADDRESS_SIZE == 64)
        {
          return ktl::numeric_limits<uint64_t>::max ();
        }
      else
        {
          return (uint64_t{ 1u } << MAX_PHYSICAL_ADDRESS_SIZE) - 1;
        }
    }();

  using paging_traits::TABLE_ALIGNMENT_LOG2;
  static_assert (TABLE_ALIGNMENT_LOG2 < 64);

  static constexpr unsigned int NUM_TABLE_ENTRIES_LOG2
      = paging_traits::NUM_TABLE_ENTRIES_LOG2;

  using paging_traits::VIRTUAL_ADDRESS_EXTENSION;

  static constexpr level_type FIRST_LEVEL = LEVELS.front ();
  static constexpr level_type LAST_LEVEL = LEVELS.back ();

  /// A table's physical alignment at any level.
  static constexpr uint64_t TABLE_ALIGNMENT = uint64_t{ 1u }
                                              << TABLE_ALIGNMENT_LOG2;

  /// The number of table entries at a given level.
  static constexpr uint64_t NUM_TABLE_ENTRIES = uint64_t{ 1u }
                                                << NUM_TABLE_ENTRIES_LOG2;

  // The table_entry<...>::value_type if they're all the same, else void.
  using entry_value_type = ktl::conditional_t<
      []<size_t... I> (ktl::index_sequence<I...>) -> bool
        {
          return (ktl::is_same_v<typename table_entry<LEVELS[I]>::value_type,
                                 typename table_entry<FIRST_LEVEL>::value_type>
                  && ...);
        }(ktl::make_index_sequence<LEVELS.size ()> ()),
      typename table_entry<FIRST_LEVEL>::value_type, void>;
  // The entry value types should all coincide.
  static_assert (!ktl::is_void_v<entry_value_type>);

  /// The size in bytes of an entry at a given level.
  static constexpr uint64_t ENTRY_SIZE = sizeof (entry_value_type);

  /// The size in bytes of a table at a given level.
  static constexpr uint64_t TABLE_SIZE = ENTRY_SIZE * NUM_TABLE_ENTRIES;

  /// The level after `Level`. Must be used in a constexpr context in
  /// which `Level` is not the last.
  template <level_type Level>
  static constexpr level_type NEXT_LEVEL = [] ()
    {
      static_assert (Level != LEVELS.back ());
      constexpr auto it = ktl::find (LEVELS.begin (), LEVELS.end (), Level);
      static_assert (it != LEVELS.end ());
      return *ktl::next (it);
    }();

  /// The virtual address bit range at a given level that serves as the index
  /// into a page table at that level.
  template <level_type Level>
  static constexpr virtual_address_bit_range VIRTUAL_ADDRESS_BIT_RANGE = [] ()
    { return paging::template get_virtual_address_bit_range<Level> (); }();

  /// The size of a would-be page if mapped from a given level.
  template <level_type Level>
  static constexpr uint64_t MAP_SIZE
      = uint64_t{ 1u } << VIRTUAL_ADDRESS_BIT_RANGE<Level>.low;

  static constexpr uint64_t PAGE_SIZE = MAP_SIZE<LAST_LEVEL>;

  /// The number of addressable bits in a virtual address (i.e., its "size"),
  /// currently the maximum possible.
  static constexpr unsigned int VIRTUAL_ADDRESS_SIZE
      = VIRTUAL_ADDRESS_BIT_RANGE<LEVELS[0]>.high + 1;

  /// The virtual address marking the (exclusive) end of the lower range, if
  /// parameterized by paging_traits.
  static constexpr ktl::optional<uint64_t> LOWER_VIRTUAL_ADDRESS_RANGE_END
      = [] ()
    {
      if constexpr (VIRTUAL_ADDRESS_EXTENSION
                    == virtual_address_extension::VALUE_1)
        {
          return ktl::nullopt;
        }
      constexpr bool is_canonical
          = VIRTUAL_ADDRESS_EXTENSION == virtual_address_extension::CANONICAL;
      constexpr size_t lower_va_width
          = VIRTUAL_ADDRESS_SIZE - (is_canonical ? 1 : 0);
      static_assert (lower_va_width < 64);
      return uint64_t{ 1u } << lower_va_width;
    }();

  /// The virtual address marking the beginning of the upper range, if
  /// parameterized by paging_traits.
  static constexpr ktl::optional<uint64_t> UPPER_VIRTUAL_ADDRESS_RANGE_START
      = [] ()
    {
      if constexpr (VIRTUAL_ADDRESS_EXTENSION
                    == virtual_address_extension::VALUE_0)
        {
          return ktl::nullopt;
        }
      constexpr bool is_canonical
          = VIRTUAL_ADDRESS_EXTENSION == virtual_address_extension::CANONICAL;
      constexpr size_t upper_va_width
          = VIRTUAL_ADDRESS_SIZE - (is_canonical ? 1 : 0);
      static_assert (upper_va_width < 64);
      return -(uint64_t{ 1u } << upper_va_width);
    }();

  ///
  /// Main paging trait methods.
  ///
  /// I/O is abstracted via a `PaddrToTableIo` callable that maps the physical
  /// address (of a page table) to an I/O provider intended for reading from
  /// and writing to entries in that table, where offset represents the index.
  ///

  /// A diagnostic utility that returns the page information associated with a
  /// mapped virtual address `vaddr`. `kbl::failed` is returned if a
  /// non-present table entry was encountered.
  template <typename PaddrToTableIo>
  static kbl::result<paging_query_result, kbl::failed>
  query (uint64_t root_paddr, PaddrToTableIo &&paddr_to_io, uint64_t vaddr)
  {
    readonly_terminal_visitor visitor (
        [vaddr] (const auto &terminal)
          {
            return paging_query_result{
          .paddr = terminal_address(terminal, vaddr),
          .page = page_info(terminal),
          .access =
              access_permissions{
                  .readable = terminal.readable(),
                  .writable = terminal.writable(),
                  .executable = terminal.executable(),
                  .user_accessible = terminal.user_accessible(),
              },
      };
          });
    return visit_page_tables (root_paddr,
                              ktl::forward<PaddrToTableIo> (paddr_to_io),
                              visitor, vaddr);
  }

  /// Attempts to map `[input_vaddr, input_vaddr + size)` to
  /// `[output_paddr, output_paddr + size)` with the provided settings.
  /// `input_vaddr` and `output_vaddr` must both be aligned to the smallest
  /// possible page size, and `size` must be a multiple of it. The mapping
  /// must be a fresh one; this operation will return an error of type
  /// `kAlreadyAllocated` if it encounters an existing mapping. The mapping
  /// will proceed incrementally, mapping the largest possible page for each
  /// increasing subrange.
  ///
  /// Page table allocation is abstracted by an `PageTableAllocator` callable
  /// with a signature of
  /// ```
  /// ktl::optional<uint64_t>(uint64_t size, uint64_t alignment)
  /// ```
  /// ktl::nullopt being returned in the event of an allocation failure.
  ///
  /// `settings` represents the set of page-related settings to apply to a
  /// new, zero-filled, terminal entry.
  template <typename PaddrToIoProvider, typename PageTableAllocator>
  static kbl::result<void, map_error>
  map (uint64_t root_paddr,                 //
       PaddrToIoProvider &&paddr_to_io_arg, //
       PageTableAllocator allocator,        //
       const system_state &state,           //
       uint64_t input_vaddr,                //
       uint64_t size,                       //
       uint64_t output_paddr,               //
       const map_settings &settings)
  {
    auto &&paddr_to_io = ktl::forward<PaddrToIoProvider> (paddr_to_io_arg); //
    static_assert (
        ktl::is_invocable_r_v<ktl::optional<uint64_t>, PageTableAllocator,
                              uint64_t, uint64_t>);

    constexpr uint64_t min_page_size = TABLE_ALIGNMENT;
    LX_ASSERT_MSG ((input_vaddr % min_page_size) == 0,
                   "virtual address %#" PRIx64 " must be %#" PRIx64 "-aligned",
                   input_vaddr, min_page_size);
    LX_ASSERT_MSG ((output_paddr % min_page_size) == 0,
                   "physical address %#" PRIx64 " must be %#" PRIx64
                   "-aligned",
                   output_paddr, min_page_size);
    LX_ASSERT_MSG (size % min_page_size == 0,
                   "size %#" PRIx64 " must be a multiple of %#" PRIx64, size,
                   min_page_size);

    // mapping_visitor tracks the range to be mapped, mapping and updating
    // the current mappable window on successive calls.
    //
    // TODO(joshuaseaton): Repeated calls to visit_page_tables() does redundant
    // walking. The current walk is also not conducive to marking adjacent
    // entries as being part of the same contiguous mapping, when appropriate,
    // in order to optimize the TLB use.
    mapping_visitor mapper (ktl::move (allocator), state, input_vaddr, size,
                            output_paddr, settings);
    while (mapper.unmapped_size () > 0)
      {
        auto result = visit_page_tables (root_paddr, paddr_to_io, mapper,
                                         mapper.next_vaddr ());
        if (result.is_error ())
          {
            return result.take_error ();
          }
      }
    return kbl::ok ();
  }

  ///
  /// Additional primitives.
  ///
  /// The following types and methods define more abstracted paging primitives.
  /// Central to these is the notion of a "(page table) visitor". A visitor
  /// abstracts the visitation logic of page table entries encountered during
  /// a page table walk. It is represented by a type with the overloaded call
  /// signatures
  /// ```
  /// ktl::optional<Value>(table_io& io,
  ///                      table_entry<Level>& entry,
  ///                      uint64_t table_paddr);
  /// ```
  /// for some I/O provider `table_io` and some value type `Value`, for every
  /// `Level` in `LEVELS`. The I/O provider is passed to permit the visitor to
  /// make modifications when desired. When a visitor returns `ktl::nullopt`
  /// that is a directive to continue translation to the next entry; otherwise,
  /// the returned value signifies that the visitor is done visiting, that the
  /// walk should terminate, and that this value should be plumbed back up to
  /// whatever is orchestrating the walk. We refer to `Value` as the "value type"
  /// of a visitor.
  ///
  /// A visitor must return a non-null value before the walk terminates;
  /// otherwise, the walk panics.
  ///

  /// This type is a helper for validating that `Visitor` does indeed meet the
  /// API expectations of a page table visitor (at least when specialized with
  /// `table_io`).
  template <typename Visitor, class table_io> class visit_result
  {
  private:
    template <level_type Level> struct result_at
    {
      static_assert (ktl::is_invocable_v<Visitor, table_io &,
                                         table_entry<Level> &, uint64_t>);
      using type = ktl::invoke_result_t<Visitor, table_io &,
                                        table_entry<Level> &, uint64_t>;

      using value_type = typename type::value_type;
      static_assert (ktl::is_same_v<type, ktl::optional<value_type>>);
    };

  public:
    using value_type = typename result_at<FIRST_LEVEL>::value_type;
    using type = ktl::optional<value_type>;

  private:
    template <size_t... LevelIndex>
    static constexpr bool
    value_types_coincide (ktl::index_sequence<LevelIndex...>)
    {
      return (
          ktl::is_same_v<value_type,
                         typename result_at<LEVELS[LevelIndex]>::value_type>
          && ...);
    }
    static_assert (
        value_types_coincide (ktl::make_index_sequence<LEVELS.size ()>{}));
  };

  /// The value type of a visitor.
  template <typename Visitor, class TableIo>
  using visit_value = typename visit_result<Visitor, TableIo>::value_type;

  /// The type of I/O provider associated with a `PaddrToTableIo`.
  template <typename PaddrToTableIo>
  using table_io = ktl::invoke_result_t<PaddrToTableIo, uint64_t>;

  /// Walk the page tables rooted at `table_paddr` for a given virtual address
  /// and visitor.
  template <typename PaddrToTableIo, typename Visitor>
  static visit_value<Visitor, table_io<PaddrToTableIo>>
  visit_page_tables (uint64_t table_paddr,         //
                     PaddrToTableIo &&paddr_to_io, //
                     Visitor &&visitor,            //
                     uint64_t vaddr)
  { //
    assert_valid_virtual_address (vaddr);
    return visit_page_tables_from<FIRST_LEVEL> (
        table_paddr, ktl::forward<PaddrToTableIo> (paddr_to_io),
        ktl::forward<Visitor> (visitor), vaddr);
  }

  /// A simple read-only visitor that returns information based on the terminal
  /// entry encountered. The logic at the terminal level and visitor's return
  /// value are parameterized by `OnTerminalEntry`: called only on terminal
  /// entries this type is callable on `const table_entry<Level>&` for each
  /// level in `LEVELS` with a uniform return type. Representing its return
  /// type as `terminal_result`, the value type of the visitor is then
  /// `kbl::result<terminal_result, kbl::failed>`, where `kbl::failed` is
  /// returned in the event of encountering an unexpected, non-present entry.
  template <typename OnTerminalEntry> class readonly_terminal_visitor
  {
  private:
    template <level_type Level> struct terminal_result_at
    {
      static_assert (
          ktl::is_invocable_v<OnTerminalEntry, const table_entry<Level> &>);
      using type
          = ktl::invoke_result_t<OnTerminalEntry, const table_entry<Level> &>;
    };

  public:
    using terminal_result = typename terminal_result_at<FIRST_LEVEL>::type;

    /// The value type of the visitor.
    using value_type = kbl::result<terminal_result, kbl::failed>;

    explicit readonly_terminal_visitor (OnTerminalEntry on_terminal)
        : m_on_terminal (ktl::move (on_terminal))
    {
    }

    template <class table_io, level_type Level>
    ktl::optional<value_type>
    operator() (table_io &, table_entry<Level> &entry, uint64_t)
    {
      if (!entry.present ())
        {
          return kbl::failed ();
        }
      if (entry.terminal ())
        {
          return kbl::ok (m_on_terminal (entry));
        }
      return {};
    }

  private:
    template <size_t LevelIndex>
    static constexpr void
    terminal_results_coincide ()
    {
      static_assert (ktl::is_same_v<
                     terminal_result,
                     typename terminal_result_at<LEVELS[LevelIndex]>::type>);
    }
    template <size_t... LevelIndex>
    static constexpr bool
    terminal_results_coincide (ktl::index_sequence<LevelIndex...>)
    {
      (terminal_results_coincide<LevelIndex> (), ...);
      return true;
    }
    static_assert (terminal_results_coincide (
        ktl::make_index_sequence<LEVELS.size ()>{}));

    OnTerminalEntry m_on_terminal;
  };

  template <typename OnTerminalEntry>
  readonly_terminal_visitor (OnTerminalEntry &&)
      -> readonly_terminal_visitor<ktl::decay_t<OnTerminalEntry>>;

private:
  // TODO(https://fxbug.dev/42081428): Once hwreg is constexpr-friendly, we can add a static
  // assert that zeroed entries at any level report as non-present.

  /// A visitor tailor-made to help perform a mapping of
  /// `[input_vaddr, input_vaddr + size)` to
  /// `[output_paddr, output_paddr + size)` in the context of `map()`. Calling
  /// `visit_page_tables()` with this visitor will attempt to map the largest
  /// possible page contained within the given virtual range, updating the
  /// values describing the virtual and physical ranges provided on
  /// construction. Repeated calls to `visit_page_tables()` can then be made to
  /// fully map the region.
  template <typename PageTableAllocator> class mapping_visitor
  {
  public:
    using value_type = kbl::result<void, map_error>;

    mapping_visitor (PageTableAllocator page_table_allocator, //
                     const system_state &state,               //
                     uint64_t input_vaddr,                    //
                     uint64_t size,                           //
                     uint64_t output_paddr,                   //
                     const map_settings &settings)            //
        : m_allocator (ktl::move (page_table_allocator)), m_state (state),
          m_input_vaddr (input_vaddr), m_size (size),
          m_output_paddr (output_paddr), m_settings (settings)
    {
    }

    /// The size of the range yet to be mapped.
    uint64_t
    unmapped_size () const
    {
      return m_size;
    }

    /// The next virtual address to be mapped.
    uint64_t
    next_vaddr () const
    {
      return m_input_vaddr;
    }

    template <typename table_io, level_type Level>
    ktl::optional<kbl::result<void, map_error>>
    operator() (table_io &&io_arg, table_entry<Level> &entry,
                uint64_t table_paddr)
    {
      auto &&io = ktl::forward<table_io> (io_arg);
      auto to_error
          = [entry_paddr = table_paddr + ENTRY_SIZE * entry.reg_addr (),
             vaddr = m_input_vaddr] (map_error::error_type type) -> map_error
        { return { .paddr = entry_paddr, .vaddr = vaddr, .type = type }; };

      // If we reach a non-terminal entry, carry on with the translation.
      // Otherwise, the desired mapping cannot be a fresh one.
      if (entry.present ())
        {
          if (entry.terminal ())
            {
              return kbl::error (
                  to_error (map_error::error_type::ALREADY_MAPPED));
            }
          return {};
        }

      bool terminal
          = paging_traits::template level_can_be_terminal<Level> (m_state)
            &&                                      //
            MAP_SIZE<Level> <= m_size &&            //
            m_input_vaddr % MAP_SIZE<Level> == 0 && //
            m_output_paddr % MAP_SIZE<Level> == 0;  //

      // We do not constrain the access permissions of intermediate entries,
      // leaving that instead to terminal ones.
      constexpr access_permissions max_intermediate_access
          = access_permissions{
              .readable = true,
              .writable = true,
              .executable = true,
              .user_accessible = true,
            };

      // At this point, the entry is not present. Unless we intend to terminate
      // at this level, we will need to allocate the next level table.
      paging_settings settings{
        .present = true,
        .terminal = terminal,
        .access = {},
      };
      if (terminal)
        {
          settings.address = m_output_paddr;
          settings.access = m_settings.access;
          settings.memory = m_settings.memory;
          settings.global = m_settings.global;
        }
      else
        {
          ktl::optional<uint64_t> new_table_paddr
              = m_allocator (TABLE_SIZE, TABLE_ALIGNMENT);
          if (!new_table_paddr)
            {
              return kbl::error (
                  to_error (map_error::error_type::ALLOCATION_FAILURE));
            }
          settings.address = *new_table_paddr;
          settings.access = max_intermediate_access;
        }
      entry.set (m_state, settings);
      entry.write_to (&io);

      if (terminal)
        {
          m_input_vaddr += MAP_SIZE<Level>;
          m_output_paddr += MAP_SIZE<Level>;
          m_size -= MAP_SIZE<Level>;
          return kbl::ok ();
        }
      return {};
    }

  private:
    PageTableAllocator m_allocator;
    const system_state m_state;
    uint64_t m_input_vaddr;
    uint64_t m_size;
    uint64_t m_output_paddr;
    const map_settings m_settings;
  };

  template <typename PageTableAllocator>
  mapping_visitor (PageTableAllocator, ...)
      -> mapping_visitor<PageTableAllocator>;

  // A private helper for defining VIRTUAL_ADDRESS_BIT_RANGE.
  template <level_type Level>
  static constexpr virtual_address_bit_range
  get_virtual_address_bit_range ()
  {
    constexpr auto range = [] () -> virtual_address_bit_range
      {
        if constexpr (Level == LEVELS.back ())
          {
            return {
              .high = TABLE_ALIGNMENT_LOG2 + NUM_TABLE_ENTRIES_LOG2 - 1,
              .low = TABLE_ALIGNMENT_LOG2,
            };
          }
        else
          {
            constexpr auto next_range
                = get_virtual_address_bit_range<NEXT_LEVEL<Level>> ();
            return {
              .high = next_range.high + 1 + NUM_TABLE_ENTRIES_LOG2 - 1,
              .low = next_range.high + 1,
            };
          }
      }();
    static_assert (64 > range.high);
    static_assert (range.high >= range.low);
    static_assert (range.low >= TABLE_ALIGNMENT_LOG2);
    return range;
  }

  static void
  assert_valid_virtual_address (uint64_t vaddr)
  {
    if constexpr (VIRTUAL_ADDRESS_EXTENSION
                  == virtual_address_extension::CANONICAL)
      {
        LX_DEBUG_ASSERT (LOWER_VIRTUAL_ADDRESS_RANGE_END);
        LX_DEBUG_ASSERT (UPPER_VIRTUAL_ADDRESS_RANGE_START);
        LX_DEBUG_ASSERT_MSG (
            vaddr < *LOWER_VIRTUAL_ADDRESS_RANGE_END
                || vaddr >= *UPPER_VIRTUAL_ADDRESS_RANGE_START,
            "virtual address %#" PRIx64 " must be within [0, %#" PRIx64
            ") or [%#" PRIx64 ", 0xffff'ffff'ffff'ffff]",
            vaddr, *LOWER_VIRTUAL_ADDRESS_RANGE_END,
            *UPPER_VIRTUAL_ADDRESS_RANGE_START);
      }
    else if constexpr (VIRTUAL_ADDRESS_EXTENSION
                       == virtual_address_extension::VALUE_0)
      {
        LX_DEBUG_ASSERT (LOWER_VIRTUAL_ADDRESS_RANGE_END);
        LX_DEBUG_ASSERT_MSG (vaddr < *LOWER_VIRTUAL_ADDRESS_RANGE_END,
                             "virtual address %#" PRIx64
                             " must be within [0, %#" PRIx64 ")",
                             vaddr, *LOWER_VIRTUAL_ADDRESS_RANGE_END);
      }
    else if constexpr (VIRTUAL_ADDRESS_EXTENSION
                       == virtual_address_extension::VALUE_1)
      {
        LX_DEBUG_ASSERT (UPPER_VIRTUAL_ADDRESS_RANGE_START);
        LX_DEBUG_ASSERT_MSG (vaddr >= *UPPER_VIRTUAL_ADDRESS_RANGE_START,
                             "virtual address %#" PRIx64
                             " must be within [%#" PRIx64
                             ", 0xffff'ffff'ffff'ffff]",
                             vaddr, *UPPER_VIRTUAL_ADDRESS_RANGE_START);
      }
  }

  /// A helper routine for `visit_page_tables()` starting a given level, allowing
  /// for a straightforward recursive(ish) definition.
  template <level_type Level, typename PaddrToTableIo, typename Visitor>
  static visit_value<Visitor, table_io<PaddrToTableIo>>
  visit_page_tables_from (uint64_t table_paddr,         //
                          PaddrToTableIo &&paddr_to_io, //
                          Visitor &&visitor,            //
                          uint64_t vaddr)
  { //
    static_assert (ktl::find (LEVELS.begin (), LEVELS.end (), Level)
                   != LEVELS.end ());

    LX_DEBUG_ASSERT (table_paddr <= MAX_PHYSICAL_ADDRESS);
    auto io = paddr_to_io (table_paddr);

    constexpr virtual_address_bit_range bit_range
        = VIRTUAL_ADDRESS_BIT_RANGE<Level>;
    uint32_t entry_index
        = kbl::extract_bits<bit_range.high, bit_range.low, uint32_t> (vaddr);

    table_entry<Level> entry
        = hwreg::register_addr<table_entry<Level>> (entry_index)
              .read_from (&io);
    if (auto result = visitor (io, entry, table_paddr))
      {
        return *result;
      }
    if constexpr (Level == LEVELS.back ())
      {
        LX_PANIC ("Page table visitor did not terminate the walk; there are "
                  "no more levels to visit");
      }
    else
      {
        return visit_page_tables_from<NEXT_LEVEL<Level>> (
            entry.address (), ktl::forward<PaddrToTableIo> (paddr_to_io),
            ktl::forward<Visitor> (visitor), vaddr);
      }
  }

  template <level_type Level>
  static constexpr uint64_t
  terminal_address (const table_entry<Level> &terminal, uint64_t vaddr)
  {
    LX_DEBUG_ASSERT (terminal.terminal ());
    constexpr uint64_t alignment_log2 = VIRTUAL_ADDRESS_BIT_RANGE<Level>.low;
    return terminal.address ()
           | kbl::extract_bits<alignment_log2 - 1, 0, uint64_t> (vaddr);
  }

  template <level_type Level>
  static constexpr paging_query_result::page_info
  page_info (const table_entry<Level> &terminal)
  {
    LX_DEBUG_ASSERT (terminal.terminal ());
    return {
      .paddr = terminal.address (),
      .size = MAP_SIZE<Level>,
    };
  }
};

} // namespace arch

#endif // LIB_ARCH_PAGING_H
