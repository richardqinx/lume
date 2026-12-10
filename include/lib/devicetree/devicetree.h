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
// Allocation-free Flattened Devicetree (DTB/FDT) parser and property decoder.
// Adapted from Zircon's lib/devicetree/devicetree.h (Devicetree spec v0.3).

#ifndef DEVICETREE_DEVICETREE_H
#define DEVICETREE_DEVICETREE_H

#include <lib/devicetree/internal/devicetree.h>
#include <kbl/intrusive_container_utils.h>
#include <kbl/intrusive_double_list.h>
#include <kbl/result.h>
#include <ktl/array.h>
#include <ktl/byte.h>
#include <ktl/iterator.h>
#include <ktl/numeric.h>
#include <ktl/optional.h>
#include <ktl/span.h>
#include <ktl/string_view.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace devicetree
{

// Views and utilities for flattened binary devicetrees (.dtb), used by Lume's
// low-level firmware discovery. The representation follows Devicetree v0.3:
// https://devicetree-specification.readthedocs.io/en/v0.3/
// Strings and properties borrow storage from the supplied blob; the library
// does not allocate that storage or take ownership of it.

using byte_view = ktl::span<const uint8_t>;

// Defaults from the specification's "#address-cells and #size-cells" section.
inline constexpr uint32_t REG_DEFAULT_ADDRESS_CELLS = 2;
inline constexpr uint32_t REG_DEFAULT_SIZE_CELLS = 1;

// Individual N-tuple element of a `prop-encoded-array`. Each field consists of
// 32-bit big-endian cells. For example, a 16-byte two-field element with cells
// A B C D and two cells per field decodes as:
//     A   B      C   D
//    u32 u32    u32 u32  => two fields in a 16-byte element
//   field 1 = (A << 32) | B
//   field 2 = (C << 32) | D
// A, B, C, and D here denote the cells after conversion to native endianness.
template <size_t N> class prop_encoded_array_element
{
public:
  static constexpr size_t FIELDS = N;

  constexpr prop_encoded_array_element () = default;
  constexpr prop_encoded_array_element (const prop_encoded_array_element &)
      = default;
  constexpr prop_encoded_array_element &
  operator= (const prop_encoded_array_element &) = default;

  constexpr prop_encoded_array_element (byte_view raw_element,
                                        const ktl::array<size_t, N> &num_cells)
  {
    size_t offset = 0;
    for (size_t i = 0; i < N; ++i)
      {
        if (num_cells[i] == 0)
          {
            continue;
          }
        m_elements[i] = internal::parse_cells (
            raw_element.subspan (offset, sizeof (uint32_t) * num_cells[i]),
            static_cast<uint32_t> (num_cells[i]));
        offset += num_cells[i] * sizeof (uint32_t);
      }
  }

  [[nodiscard]] constexpr ktl::optional<uint64_t>
  operator[] (size_t index) const noexcept
  {
    return m_elements[index];
  }

private:
  ktl::array<ktl::optional<uint64_t>, N> m_elements{};
};

// Represents a `prop-encoded-array` of N-tuples. ElementType::FIELDS supplies
// N. Specific property element types derive
// from prop_encoded_array_element<N> and add named accessors for each field;
// see reg_property_element and reg_property for the two-field example.
template <typename ElementType, size_t N = ElementType::FIELDS>
class prop_encoded_array
{
public:
  static_assert (
      ktl::is_base_of_v<prop_encoded_array_element<N>, ElementType>);

  constexpr prop_encoded_array () = default;

  template <typename... Elements>
  explicit constexpr prop_encoded_array (byte_view data, Elements... num_cells)
      : m_cells_for_elements ({ static_cast<size_t> (num_cells)... }),
        m_entry_size (ktl::accumulate (
            m_cells_for_elements.begin (), m_cells_for_elements.end (),
            size_t{ 0 }, [] (size_t acc, size_t cells)
              { return acc + cells * sizeof (uint32_t); })),
        m_prop_encoded_raw (data)
  {
    static_assert (sizeof...(Elements) == N);
    LX_ASSERT (m_entry_size == 0
               || m_prop_encoded_raw.size () % m_entry_size == 0);
  }

  [[nodiscard]] constexpr ElementType
  operator[] (size_t index) const
  {
    LX_ASSERT (index * m_entry_size < m_prop_encoded_raw.size ());
    return ElementType (
        m_prop_encoded_raw.subspan (index * m_entry_size, m_entry_size),
        m_cells_for_elements);
  }

  // Number of entries, accounting for the configured cells in every field.
  [[nodiscard]] constexpr size_t
  size () const noexcept
  {
    if (m_entry_size == 0)
      {
        return 0;
      }
    return m_prop_encoded_raw.size () / m_entry_size;
  }

private:
  ktl::array<size_t, N> m_cells_for_elements{};
  size_t m_entry_size = 0;
  byte_view m_prop_encoded_raw{};
};

// Stack-linked devicetree node name element (zero dynamic allocation,
// arbitrary depth via kbl::doubly_linked_list).
struct node
    : public ktl::string_view,
      public kbl::doubly_linked_listable<node *, kbl::node_options::ALLOW_COPY>
{
  explicit constexpr node (ktl::string_view name) noexcept
      : ktl::string_view (name)
  {
  }

  // Node-name component before '@'; see v0.3 "Node Names" requirements.
  [[nodiscard]] constexpr ktl::string_view
  name () const noexcept
  {
    const size_t ind = find_first_of ('@');
    if (ind == ktl::string_view::npos)
      {
        return static_cast<ktl::string_view> (*this);
      }
    return substr (0, ind);
  }

  // Unit address after '@', or an empty view if the name has no unit address.
  [[nodiscard]] constexpr ktl::string_view
  address () const noexcept
  {
    const size_t ind = find_first_of ('@');
    if (ind == ktl::string_view::npos)
      {
        return ktl::string_view{};
      }
    return substr (ind + 1);
  }
};

struct resolved_path;

// Rooted path of nodes in a devicetree (no hardcoded depth limit). Iteration
// exposes the components in root-to-node order with implied '/' separators,
// using stack-resident intrusive nodes rather than an owning list.
struct node_path : public kbl::sized_doubly_linked_list<node *>
{
  // Relationship of this path to another encoded path.
  enum class comparison
  {
    // Both paths identify the same node.
    EQUAL,
    // This node is the other's immediate parent.
    PARENT,
    // This node is an ancestor more than one edge above the other.
    INDIRECT_ANCESTOR,
    // This node is the other's immediate child.
    CHILD,
    // This node is a descendant more than one edge below the other.
    INDIRECT_DESCENDENT,
    // Neither node is in the other's lineage.
    MISMATCH,
  };

  // Compare against a slash-separated string path.
  [[nodiscard]] bool
  operator== (ktl::string_view path) const
  {
    return compare_with (path) == comparison::EQUAL;
  }

  [[nodiscard]] bool
  is_parent_of (ktl::string_view path) const
  {
    return compare_with (path) == comparison::PARENT;
  }

  [[nodiscard]] bool
  is_ancestor_of (ktl::string_view path) const
  {
    const comparison result = compare_with (path);
    return result == comparison::PARENT
           || result == comparison::INDIRECT_ANCESTOR;
  }

  [[nodiscard]] bool
  is_child_of (ktl::string_view path) const
  {
    return compare_with (path) == comparison::CHILD;
  }

  [[nodiscard]] bool
  is_descendent_of (ktl::string_view path) const
  {
    const comparison result = compare_with (path);
    return result == comparison::CHILD
           || result == comparison::INDIRECT_DESCENDENT;
  }

  [[nodiscard]] comparison compare_with (ktl::string_view path) const;

  // Equivalent comparisons against a resolved alias-prefix/suffix pair.
  [[nodiscard]] bool
  operator== (const resolved_path &path) const
  {
    return compare_with (path) == comparison::EQUAL;
  }

  [[nodiscard]] bool
  is_parent_of (const resolved_path &path) const
  {
    return compare_with (path) == comparison::PARENT;
  }

  [[nodiscard]] bool
  is_ancestor_of (const resolved_path &path) const
  {
    const comparison result = compare_with (path);
    return result == comparison::PARENT
           || result == comparison::INDIRECT_ANCESTOR;
  }

  [[nodiscard]] bool
  is_child_of (const resolved_path &path) const
  {
    return compare_with (path) == comparison::CHILD;
  }

  [[nodiscard]] bool
  is_descendent_of (const resolved_path &path) const
  {
    const comparison result = compare_with (path);
    return result == comparison::CHILD
           || result == comparison::INDIRECT_DESCENDENT;
  }

  [[nodiscard]] comparison compare_with (const resolved_path &path) const;
};

// Forward-iterable view over a separator-delimited string list (default NUL).
// Iterate a string property containing NUL-separated strings, or use '/' to
// iterate path components. A trailing separator does not introduce another
// element after it, matching the specification's string-list convention.
template <char Separator = '\0'> class string_list
{
public:
  class iterator
  {
  public:
    using difference_type = ptrdiff_t;
    using value_type = ktl::string_view;
    using pointer = ktl::string_view *;
    using reference = ktl::string_view &;
    using iterator_category = ktl::forward_iterator_tag;

    constexpr iterator () noexcept = default;
    constexpr iterator (const iterator &) noexcept = default;
    constexpr iterator &operator= (const iterator &) noexcept = default;

    [[nodiscard]] constexpr bool
    operator== (const iterator &other) const noexcept
    {
      return m_len == other.m_len && m_rest.size () == other.m_rest.size ();
    }

    constexpr iterator &
    operator++ () noexcept
    {
      if (m_len == ktl::string_view::npos || m_len == m_rest.size () - 1)
        {
          *this = iterator{};
        }
      else
        {
          m_rest = m_rest.substr (m_len + 1);
          m_len = m_rest.empty () ? 0 : m_rest.find_first_of (Separator);
        }
      return *this;
    }

    constexpr iterator
    operator++ (int) noexcept
    {
      iterator old = *this;
      ++(*this);
      return old;
    }

    [[nodiscard]] constexpr ktl::string_view
    operator* () const noexcept
    {
      return m_rest.substr (0, m_len);
    }

  private:
    friend class string_list;

    ktl::string_view m_rest{};
    size_t m_len = ktl::string_view::npos;
  };
  using const_iterator = iterator;

  constexpr explicit string_list (ktl::string_view str) noexcept : m_data (str)
  {
  }

  [[nodiscard]] constexpr iterator
  begin () const noexcept
  {
    iterator it;
    it.m_rest = m_data;
    it.m_len = m_data.find_first_of (Separator);
    return it;
  }

  [[nodiscard]] constexpr iterator
  end () const noexcept
  {
    return iterator{};
  }

private:
  ktl::string_view m_data;
};

class property_decoder;

// One reg entry: [address, size], each encoded by its configured cell count.
// Address/size cell counts come from the node's parent. The property commonly
// describes memory-mapped register banks; see v0.3's "reg" property section.
class reg_property_element : public prop_encoded_array_element<2>
{
public:
  using prop_encoded_array_element<2>::prop_encoded_array_element;

  [[nodiscard]] constexpr ktl::optional<uint64_t>
  address () const noexcept
  {
    return (*this)[0];
  }

  [[nodiscard]] constexpr ktl::optional<uint64_t>
  size () const noexcept
  {
    return (*this)[1];
  }
};

class reg_property : public prop_encoded_array<reg_property_element>
{
public:
  [[nodiscard]] static ktl::optional<reg_property>
  create (uint32_t num_address_cells, uint32_t num_size_cells,
          byte_view bytes);

  [[nodiscard]] static ktl::optional<reg_property>
  create (const property_decoder &decoder, byte_view bytes);

private:
  using prop_encoded_array<reg_property_element>::prop_encoded_array;
};

// One ranges entry: [child bus address, parent bus address, length]. See the
// specification's "ranges" property section for bus-to-parent translations.
class ranges_property_element : public prop_encoded_array_element<3>
{
public:
  using prop_encoded_array_element<3>::prop_encoded_array_element;

  [[nodiscard]] constexpr ktl::optional<uint64_t>
  child_bus_address () const noexcept
  {
    return (*this)[0];
  }

  [[nodiscard]] constexpr ktl::optional<uint64_t>
  parent_bus_address () const noexcept
  {
    return (*this)[1];
  }

  [[nodiscard]] constexpr ktl::optional<uint64_t>
  length () const noexcept
  {
    return (*this)[2];
  }
};

class ranges_property : public prop_encoded_array<ranges_property_element>
{
public:
  [[nodiscard]] static ktl::optional<ranges_property>
  create (uint32_t num_address_cells, uint32_t num_size_cells,
          uint32_t num_parent_address_cells, byte_view bytes);

  [[nodiscard]] static ktl::optional<ranges_property>
  create (const property_decoder &decoder, byte_view bytes);

  // Translate a child-bus address into its parent-bus address. For example:
  //
  //   / {
  //     #address-cells = <1>;
  //     #size-cells = <1>;
  //     foo {
  //       #address-cells = <1>;
  //       #size-cells = <1>;
  //       ranges = <0 123 4>, <4 256 4>;
  //       bar { reg = <0 2>; };
  //     };
  //   };
  //
  // bar's address 0 lies in child range [0, 4), so its parent address is 123 +
  // 0. Search the ranges in order and use the first matching entry. An empty
  // ranges property means identity mapping, distinct from an absent ranges
  // property. Return nullopt when no entry can translate the address.
  [[nodiscard]] constexpr ktl::optional<uint64_t>
  translate_child_address (uint64_t address) const
  {
    // Empty `ranges` property denotes 1:1 identity mapping.
    if (size () == 0)
      {
        return address;
      }

    for (size_t i = 0; i < size (); ++i)
      {
        const auto range = (*this)[i];
        if (!range.child_bus_address () || !range.parent_bus_address ()
            || !range.length ())
          {
            continue;
          }
        if (address >= *range.child_bus_address ()
            && address < *range.child_bus_address () + *range.length ())
          {
            return address - *range.child_bus_address ()
                   + *range.parent_bus_address ();
          }
      }
    return ktl::nullopt;
  }

private:
  using prop_encoded_array<ranges_property_element>::prop_encoded_array;
};

// Decoded status property describing whether a device node is usable. See the
// specification's "status" property section, including fail-sss codes.
class status_property
{
public:
  [[nodiscard]] static ktl::optional<status_property>
  create (ktl::optional<ktl::string_view> prop_value);

  constexpr status_property () noexcept = default;

  [[nodiscard]] constexpr bool
  is_okay () const noexcept
  {
    return m_status == status::OKAY;
  }

  [[nodiscard]] constexpr bool
  is_disabled () const noexcept
  {
    return m_status == status::DISABLED;
  }

  [[nodiscard]] constexpr bool
  is_fail () const noexcept
  {
    return m_status == status::FAIL || m_status == status::FAIL_WITH_CODE;
  }

  [[nodiscard]] constexpr ktl::optional<ktl::string_view>
  fail_code () const noexcept
  {
    if (m_status != status::FAIL_WITH_CODE)
      {
        return ktl::nullopt;
      }
    return m_code;
  }

private:
  enum class status : uint8_t
  {
    OKAY,
    DISABLED,
    FAIL,
    FAIL_WITH_CODE,
    UNKNOWN,
  };

  explicit constexpr status_property (status s,
                                      ktl::string_view code = {}) noexcept
      : m_status (s), m_code (code)
  {
  }

  status m_status = status::UNKNOWN;
  // The sss portion of fail-sss, meaningful only for FAIL_WITH_CODE.
  ktl::string_view m_code{};
};

// Borrowed property bytes with decoders for the specification's property-value
// representations. Decoding does not extend the flattened blob's lifetime.
class property_value
{
public:
  constexpr property_value (byte_view bytes) noexcept : m_bytes (bytes) {}

  [[nodiscard]] constexpr byte_view
  as_bytes () const noexcept
  {
    return m_bytes;
  }

  [[nodiscard]] constexpr ktl::optional<ktl::string_view>
  as_string () const noexcept
  {
    if (m_bytes.empty ())
      {
        return ktl::nullopt;
      }
    // Strings are specified to include a NUL, but accept an unterminated
    // property too. Trim a final NUL only when one is actually present.
    ktl::string_view str (reinterpret_cast<const char *> (m_bytes.data ()),
                          m_bytes.size ());
    if (str.back () == '\0')
      {
        str.remove_suffix (1);
      }
    return str;
  }

  [[nodiscard]] constexpr ktl::optional<string_list<>>
  as_string_list () const noexcept
  {
    const auto str = as_string ();
    if (!str.has_value ())
      {
        return ktl::nullopt;
      }
    return string_list<> (*str);
  }

  [[nodiscard]] ktl::optional<uint32_t> as_u32 () const;
  [[nodiscard]] ktl::optional<uint64_t> as_u64 () const;

  // A zero-size property encodes a Boolean whose truth is determined by its
  // name and presence; nonempty bytes are not this Boolean representation.
  [[nodiscard]] constexpr ktl::optional<bool>
  as_bool () const noexcept
  {
    if (!m_bytes.empty ())
      {
        return ktl::nullopt;
      }
    return true;
  }

  // Return a recognized status value, or nullopt for an unknown encoding.
  [[nodiscard]] ktl::optional<status_property>
  as_status () const
  {
    return status_property::create (as_string ());
  }

  // Decode reg with the parent's #address-cells/#size-cells values, defaulting
  // to 2 address cells and 1 size cell when the respective values are absent.
  [[nodiscard]] ktl::optional<reg_property>
  as_reg (const property_decoder &decoder) const
  {
    return reg_property::create (decoder, m_bytes);
  }

  // Decode ranges triplets. Child addresses and lengths use this decoder's
  // #address-cells/#size-cells; parent addresses use its parent's address cells.
  [[nodiscard]] ktl::optional<ranges_property>
  as_ranges (const property_decoder &decoder) const
  {
    return ranges_property::create (decoder, m_bytes);
  }

private:
  byte_view m_bytes;
};

struct property
{
  ktl::string_view name;
  property_value value;
};

// View of a contiguous property block in the flattened structure block, with a
// separate strings block supplying property names. See v0.3's flattened format
// "Structure Block" and "Strings Block" sections.
class properties
{
public:
  constexpr properties () noexcept = default;
  constexpr properties (const properties &) noexcept = default;
  constexpr properties &operator= (const properties &) noexcept = default;

  // The property block begins immediately after its first FDT_PROP token, or
  // represents an empty block. Neither input's storage is owned here.
  constexpr properties (byte_view property_block,
                        ktl::string_view string_block) noexcept
      : m_property_block (property_block), m_string_block (string_block)
  {
  }

  // Input iterator identified by its remaining byte span in the property
  // block. Increment seeks past this property's encoded/padded representation
  // to the next property. Decoded references still borrow the original blob.
  class iterator
  {
  public:
    using value_type = property;
    using difference_type = ptrdiff_t;
    using pointer = property *;
    using reference = property &;
    using iterator_category = ktl::input_iterator_tag;

    constexpr iterator () noexcept = default;
    constexpr iterator (const iterator &) noexcept = default;
    constexpr iterator &operator= (const iterator &) noexcept = default;

    [[nodiscard]] constexpr bool
    operator== (const iterator &it) const noexcept
    {
      return m_position.data () == it.m_position.data ()
             && m_position.size () == it.m_position.size ();
    }

    [[nodiscard]] property operator* () const;
    iterator &operator++ ();

    iterator
    operator++ (int)
    {
      auto prev = *this;
      ++(*this);
      return prev;
    }

  private:
    constexpr iterator (byte_view position,
                        ktl::string_view string_block) noexcept
        : m_position (position), m_string_block (string_block)
    {
    }
    friend class properties;

    byte_view m_position{};
    ktl::string_view m_string_block{};
  };

  [[nodiscard]] constexpr iterator
  begin () const noexcept
  {
    return iterator (m_property_block, m_string_block);
  }

  [[nodiscard]] constexpr iterator
  end () const noexcept
  {
    return iterator (byte_view (m_property_block.end (), size_t{ 0 }),
                     m_string_block);
  }

private:
  byte_view m_property_block{};
  ktl::string_view m_string_block{};
};

struct memory_reservation
{
  [[nodiscard]] constexpr uint64_t
  end () const noexcept
  {
    return start + size;
  }

  uint64_t start;
  uint64_t size;
};

class memory_reservations
{
public:
  using value_type = memory_reservation;

  class iterator
  {
  public:
    constexpr iterator () noexcept = default;
    constexpr iterator (const iterator &) noexcept = default;
    constexpr iterator &operator= (const iterator &) noexcept = default;

    [[nodiscard]] constexpr bool
    operator== (const iterator &other) const noexcept
    {
      return m_mem_rsvmap.size () == other.m_mem_rsvmap.size ();
    }

    iterator &operator++ ();

    iterator
    operator++ (int)
    {
      iterator old = *this;
      ++(*this);
      return old;
    }

    [[nodiscard]] value_type operator* () const;

  private:
    friend class memory_reservations;

    void normalize ();

    byte_view m_mem_rsvmap{};
  };
  using const_iterator = iterator;

  [[nodiscard]] iterator begin () const;

  [[nodiscard]] iterator
  end () const noexcept
  {
    return iterator{};
  }

private:
  friend class devicetree;

  byte_view m_mem_rsvmap{};
};

// Path split into resolved alias prefix and remaining suffix. The absolute
// path is prefix/suffix. For alias/suffix_path, resolving alias to /real_path/
// yields prefix=/real_path/ and suffix=suffix_path. An already absolute
// /real_path/suffix_path instead uses the whole path as prefix and an empty
// suffix. Component helpers iterate the two parts independently.
struct resolved_path
{
  using components = string_list<'/'>;

  [[nodiscard]] constexpr components
  prefix_components () const noexcept
  {
    return components (prefix);
  }

  [[nodiscard]] constexpr components
  suffix_components () const noexcept
  {
    return components (suffix);
  }

  ktl::string_view prefix{};
  ktl::string_view suffix{};
};

// Access node properties during a devicetree walk while preserving the parent
// decoder chain. The hierarchy permits correct reg, interrupt, and other
// ancestor-dependent decoding. Decoder objects and their parent links are
// walk-scoped: do not retain decoder pointers/references beyond that walk.
class property_decoder
{
public:
  enum class path_resolve_error
  {
    // Alias properties are available, but the requested alias is invalid or
    // absent; another scan cannot resolve this name from the same alias data.
    BAD_ALIAS,
    // Alias data has not been found yet; a later scan may resolve the name.
    NO_ALIASES,
  };

  constexpr property_decoder () noexcept = default;
  property_decoder (const property_decoder &) = delete;
  property_decoder (property_decoder &&) = delete;

  explicit constexpr property_decoder (
      property_decoder *parent, class properties props,
      const ktl::optional<class properties> &aliases) noexcept
      : m_parent (parent), m_properties (props),
        m_aliases (aliases.has_value () ? &(*aliases) : nullptr),
        m_cached_properties (m_properties.begin ())
  {
  }

  explicit constexpr property_decoder (property_decoder *parent,
                                       class properties props) noexcept
      : m_parent (parent), m_properties (props),
        m_cached_properties (m_properties.begin ())
  {
  }

  explicit constexpr property_decoder (class properties props) noexcept
      : property_decoder (nullptr, props)
  {
  }

  // Parent decoder, or null for the root node.
  [[nodiscard]] constexpr property_decoder *
  parent () const noexcept
  {
    return m_parent;
  }

  // Find several distinct names in one property scan, returning nullopt in
  // each missing name's position. For example:
  //   auto [name, foo, bar, other] = decoder.find_properties (
  //       "name", "foo", "bar", "other_foo");
  //   if (name.has_value ()) { ... }
  template <typename... PropertyNames>
  [[nodiscard]] constexpr ktl::array<ktl::optional<property_value>,
                                     sizeof...(PropertyNames)>
  find_properties (PropertyNames &&...property_names) const
  {
    return find_properties_impl (
        ktl::make_index_sequence<sizeof...(PropertyNames)>{},
        ktl::forward<PropertyNames> (property_names)...);
  }

  [[nodiscard]] constexpr ktl::optional<property_value>
  find_property (ktl::string_view name) const
  {
    return find_properties (name)[0];
  }

  // Look up a property and invoke the supplied property_value member decoder.
  template <auto property_value::*ValueDecoder, typename... Args>
  [[nodiscard]] constexpr auto
  find_and_decode_property (ktl::string_view name, Args &&...args) const
  {
    using return_value
        = decltype ((ktl::declval<const property_value &> ()
                     .*ValueDecoder) (ktl::forward<Args> (args)...));
    auto prop = find_property (name);
    if (!prop.has_value ())
      {
        return return_value{ ktl::nullopt };
      }
    auto *prop_val = &(*prop);
    return (prop_val->*ValueDecoder) (ktl::forward<Args> (args)...);
  }

  // Resolve an absolute or aliased path. Success contains the resolved prefix
  // and suffix; errors are typed path_resolve_error values, not retry booleans.
  // NO_ALIASES permits a later scan; BAD_ALIAS denotes an unresolved/invalid
  // alias despite available alias data.
  [[nodiscard]] kbl::result<resolved_path, path_resolve_error>
  resolve_path (ktl::string_view maybe_aliased_path) const;

  // Underlying borrowed property block.
  [[nodiscard]] constexpr const class properties &
  properties () const noexcept
  {
    return m_properties;
  }

  // Cached special '#' properties, decoded on demand while scanning forward.
  [[nodiscard]] constexpr ktl::optional<uint32_t>
  num_address_cells () const
  {
    return m_cached_properties.lookup (m_cached_properties.address,
                                       m_properties.end ());
  }

  [[nodiscard]] constexpr ktl::optional<uint32_t>
  num_size_cells () const
  {
    return m_cached_properties.lookup (m_cached_properties.size,
                                       m_properties.end ());
  }

  [[nodiscard]] constexpr ktl::optional<uint32_t>
  num_interrupt_cells () const
  {
    return m_cached_properties.lookup (m_cached_properties.interrupt,
                                       m_properties.end ());
  }

  [[nodiscard]] constexpr ktl::optional<status_property>
  status () const
  {
    return m_cached_properties.lookup (m_cached_properties.status,
                                       m_properties.end ());
  }

  [[nodiscard]] constexpr bool
  is_status_ok () const
  {
    const auto s = status ();
    return !s.has_value () || s->is_okay ();
  }

  // Translate toward the root through parent-bus ranges. An absent ranges
  // property stops this implementation's translation and returns the current
  // address; malformed/nonmatching ranges return nullopt.  An empty ranges
  // property is an explicit identity step. Root has no parent translation.
  [[nodiscard]] ktl::optional<uint64_t>
  translate_address (uint64_t address) const;

private:
  struct cached_properties
  {
    explicit constexpr cached_properties () noexcept = default;
    explicit constexpr cached_properties (
        class properties::iterator start) noexcept
        : next (start)
    {
    }

    void
    try_to_populate ()
    {
      const auto [name, value] = *(next++);

      if (name == "status")
        {
          // nullopt means status was absent (equivalent to okay). Keep a
          // present but unknown value as UNKNOWN to distinguish these cases.
          status = value.as_status ().value_or (status_property{});
          return;
        }

      if (name.empty () || name[0] != '#')
        {
          return;
        }

      if (!address.has_value () && name == "#address-cells")
        {
          address = value.as_u32 ();
          return;
        }

      if (!size.has_value () && name == "#size-cells")
        {
          size = value.as_u32 ();
          return;
        }

      if (!interrupt.has_value () && name == "#interrupt-cells")
        {
          interrupt = value.as_u32 ();
          return;
        }
    }

    template <typename T>
    constexpr ktl::optional<T> &
    lookup (ktl::optional<T> &val, class properties::iterator end)
    {
      while (!val.has_value () && next != end)
        {
          try_to_populate ();
        }
      return val;
    }

    // First property not yet considered for caching. Both ordinary property
    // searches and special-property lookups advance this frontier, avoiding
    // repeated decoding of the same cell-count/status properties.
    class properties::iterator next{};
    // Cached special properties belong to this node; reg/ranges decoders
    // consult the appropriate parent when an encoding uses parent cells.
    ktl::optional<uint32_t> address{};
    ktl::optional<uint32_t> size{};
    ktl::optional<uint32_t> interrupt{};
    ktl::optional<status_property> status{};
  };

  template <size_t... Is, typename... PropertyNames>
  constexpr ktl::array<ktl::optional<property_value>, sizeof...(PropertyNames)>
  find_properties_impl (ktl::index_sequence<Is...>,
                        PropertyNames &&...property_names) const
  {
    ktl::array<ktl::optional<property_value>, sizeof...(PropertyNames)>
        result{};
    size_t count = 0;
    auto try_populate
        = [&] (auto name, size_t index, const property &prop, bool &matched)
      {
        if (!matched && !result[index].has_value () && prop.name == name)
          {
            matched = true;
            result[index] = prop.value;
            ++count;
          }
        return !matched;
      };

    visit (
        [&] (const property &prop)
          {
            bool matched = false;
            ktl::ignore
                = ((try_populate (property_names, Is, prop, matched)) && ...);
            return count != sizeof...(PropertyNames);
          });

    return result;
  }

  template <typename Visitor>
  constexpr void
  visit (Visitor &&visitor) const
  {
    for (auto it = m_properties.begin (); it != m_properties.end (); ++it)
      {
        if (m_cached_properties.next == it)
          {
            m_cached_properties.try_to_populate ();
          }
        if (!visitor (*it))
          {
            break;
          }
      }
  }

  property_decoder *m_parent = nullptr;
  class properties m_properties{};
  const class properties *m_aliases = nullptr;
  mutable cached_properties m_cached_properties{};
};

// Non-allocating view of a flattened devicetree for low-level environments.
class devicetree
{
private:
  // Type-erased callback adapter; cast back to the caller's concrete visitor
  // without a virtual base class or virtual table.
  template <typename ReturnType> class node_visitor
  {
  public:
    template <typename TypedCaller>
    explicit constexpr node_visitor (TypedCaller &callback)
        : m_typed_callback (
              [] (void *ctx, const node_path &path,
                  const property_decoder &decoder) -> ReturnType
                {
                  if constexpr (ktl::is_void_v<ReturnType>)
                    {
                      (*static_cast<TypedCaller *> (ctx)) (path, decoder);
                    }
                  else
                    {
                      return (*static_cast<TypedCaller *> (ctx)) (path,
                                                                  decoder);
                    }
                }),
          m_callback (&callback)
    {
      static_assert (
          ktl::is_invocable_r_v<ReturnType, TypedCaller, const node_path &,
                                const property_decoder &>,
          "Invalid signature for devicetree node visitor");
    }

    ReturnType
    operator() (const node_path &path, const property_decoder &decoder) const
    {
      return m_typed_callback (m_callback, path, decoder);
    }

  private:
    using callback_type
        = ReturnType (*) (void *, const node_path &, const property_decoder &);
    callback_type m_typed_callback;
    void *m_callback;
  };

  // Pre-order callbacks can prune a subtree by returning false. Post-order
  // callbacks cannot prune a subtree that has already been visited.
  using pre_order_node_visitor = node_visitor<bool>;
  using post_order_node_visitor = node_visitor<void>;

public:
  explicit devicetree () = default;
  // fdt starts at the binary header; its span bounds the permitted blob size.
  // When the accessible size is unknown, the upstream interface permits a
  // SIZE_MAX bound and dereferences only the header-reported blob length.
  // Callers must still supply accessible storage for the actual encoded blob.
  explicit devicetree (byte_view fdt);
  devicetree (const devicetree &) = default;
  explicit devicetree (ktl::span<const ktl::byte> fdt)
      : devicetree (byte_view (reinterpret_cast<const uint8_t *> (fdt.data ()),
                               fdt.size ()))
  {
  }

  devicetree &operator= (const devicetree &) = default;

  [[nodiscard]] byte_view
  fdt () const noexcept
  {
    return m_fdt;
  }

  // Header-reported total size in bytes, rather than the caller's upper bound.
  [[nodiscard]] size_t
  size_bytes () const noexcept
  {
    return m_fdt.size ();
  }

  // Depth-first traversal with callable visitors, without requiring visitor
  // inheritance. The pre-order signature is
  //   bool (const node_path &, const property_decoder &).
  // Returning false skips that node's descendants. The two-visitor form also
  // invokes a void post-order visitor after the visited node's descendants. A
  // single-visitor walk performs pre-order traversal only.
  //
  // The templated wrapper erases callback types into walk_tree, sharing the
  // traversal implementation across visitor instantiations. Walker/path/
  // decoder references are valid only during their corresponding callbacks.
  template <typename Visitor>
  void
  walk (Visitor &&visitor) const
  {
    walk (ktl::forward<Visitor> (visitor),
          [] (const node_path &, const property_decoder &) {});
  }

  template <typename PreOrderVisitor, typename PostOrderVisitor>
  void
  walk (PreOrderVisitor &&pre_order_visitor,
        PostOrderVisitor &&post_order_visitor) const
  {
    walk_internal (pre_order_visitor, post_order_visitor);
  }

  [[nodiscard]] class memory_reservations
  memory_reservations () const noexcept
  {
    class memory_reservations res;
    res.m_mem_rsvmap = m_mem_rsvmap;
    return res;
  }

private:
  // Find the four-byte-aligned end of a flattened block of properties.
  byte_view end_of_property_block (byte_view bytes) const;

  // Name forwarding-reference visitors as lvalues before making adapters.
  template <typename T, typename U>
  void
  walk_internal (T &pre_order_visitor, U &post_order_visitor) const
  {
    walk_tree (pre_order_node_visitor (pre_order_visitor),
               post_order_node_visitor (post_order_visitor));
  }

  // Shared traversal body, independent of the caller's concrete visitor types.
  void walk_tree (pre_order_node_visitor pre_order_visitor,
                  post_order_node_visitor post_order_visitor) const;

  byte_view walk_subtree (byte_view subtree, node_path *path,
                          property_decoder *parent,
                          pre_order_node_visitor &pre_order_visitor,
                          post_order_node_visitor &post_order_visitor,
                          bool visit) const;

  byte_view m_fdt{};
  // Flattened structure, property-name strings, and memory reservation blocks.
  byte_view m_struct_block{};
  ktl::string_view m_string_block{};
  byte_view m_mem_rsvmap{};
  // /aliases properties found during traversal; retained as a borrowed view.
  mutable ktl::optional<properties> m_aliases{};
};

} // namespace devicetree

#endif // DEVICETREE_DEVICETREE_H
