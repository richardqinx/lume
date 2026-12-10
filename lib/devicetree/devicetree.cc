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
// Flattened Devicetree (DTB/FDT) parser and property decoder implementation.
// Adapted from Zircon's lib/devicetree/devicetree.cc.

#include <lib/devicetree/devicetree.h>
#include <lib/devicetree/internal/devicetree.h>
#include <inttypes.h>
#include <kbl/align.h>
#include <kbl/result.h>
#include <kbl/scope_exit.h>
#include <ktl/algorithm.h>
#include <ktl/array.h>
#include <ktl/iterator.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <lume/assert.h>
#include <ktl/new.h>

namespace devicetree
{
namespace
{

constexpr uint32_t FDT_MAGIC = 0xd00dfeedU;
// The structure block tokens, named as in the spec for clarity.
constexpr uint32_t FDT_BEGIN_NODE = 0x00000001U;
constexpr uint32_t FDT_END_NODE = 0x00000002U;
constexpr uint32_t FDT_PROP = 0x00000003U;
constexpr uint32_t FDT_NOP = 0x00000004U;
constexpr uint32_t FDT_END = 0x00000009U;

// Flattened-format header; offsets are relative to the beginning of the blob.
// See the Devicetree v0.3 specification, "Header".
struct fdt_header
{
  uint32_t magic;
  uint32_t totalsize;
  uint32_t off_dt_struct;
  uint32_t off_dt_strings;
  uint32_t off_mem_rsvmap;
  uint32_t version;
  uint32_t last_comp_version;
  uint32_t boot_cpuid_phys;
  uint32_t size_dt_strings;
  uint32_t size_dt_struct;
};

// https://devicetree-specification.readthedocs.io/en/v0.3/flattened-format.html#lexical-structure
struct fdt_property
{
  uint32_t len;
  uint32_t nameoff;
};

// Structure block tokens are 4-byte aligned.
inline size_t
struct_block_align (size_t x) noexcept
{
  return kbl::align_up (x, sizeof (uint32_t));
}

using internal::read_big_endian_u32;

struct read_big_endian_u64_result
{
  uint64_t value;
  byte_view tail;
};

read_big_endian_u64_result
read_big_endian_u64 (byte_view bytes)
{
  const auto [high, tail] = read_big_endian_u32 (bytes);
  const auto [low, rest] = read_big_endian_u32 (tail);
  return {
    (static_cast<uint64_t> (high) << 32) | static_cast<uint64_t> (low),
    rest,
  };
}

struct property_block_contents
{
  // The underlying property value.
  byte_view value;
  uint32_t name_offset;
  // The 4-byte aligned tail of the property block view after the value.
  byte_view tail;
};

property_block_contents
read_property_block (byte_view bytes)
{
  LX_ASSERT (bytes.size () >= sizeof (fdt_property));
  const uint32_t prop_size
      = read_big_endian_u32 (bytes.subspan (offsetof (fdt_property, len)))
            .value;
  const auto [name_offset, block_end]
      = read_big_endian_u32 (bytes.subspan (offsetof (fdt_property, nameoff)));
  const byte_view value = block_end.subspan (0, prop_size);
  return { value, name_offset,
           block_end.subspan (struct_block_align (prop_size)) };
}

} // namespace

ktl::optional<uint32_t>
property_value::as_u32 () const
{
  if (m_bytes.size () != sizeof (uint32_t))
    {
      return ktl::nullopt;
    }
  return read_big_endian_u32 (m_bytes).value;
}

ktl::optional<uint64_t>
property_value::as_u64 () const
{
  if (m_bytes.size () != sizeof (uint64_t))
    {
      return ktl::nullopt;
    }
  return read_big_endian_u64 (m_bytes).value;
}

property
properties::iterator::operator* () const
{
  const auto [value, name_offset, tail] = read_property_block (m_position);
  (void)tail;

  LX_ASSERT_MSG (name_offset < m_string_block.size (),
                 "property name does not live in the string block");
  const ktl::string_view name_and_tail = m_string_block.substr (name_offset);
  const size_t name_end = name_and_tail.find_first_of ('\0');
  LX_ASSERT_MSG (name_end != ktl::string_view::npos,
                 "property name was not null-terminated");

  return { name_and_tail.substr (0, name_end), value };
}

properties::iterator &
properties::iterator::operator++ ()
{
  m_position = read_property_block (m_position).tail;

  // A property block might be followed by no-op tokens; seek past them if so
  // and, space provided, stop just after the next property token.
  while (!m_position.empty ())
    {
      const auto [token, tail] = read_big_endian_u32 (m_position);
      m_position = tail;
      switch (token)
        {
        case FDT_NOP:
          continue;
        case FDT_PROP:
          break;
        default:
          LX_PANIC ("unexpected token in property block: %#" PRIx32, token);
        }
      break;
    }
  return *this;
}

kbl::result<resolved_path, property_decoder::path_resolve_error>
property_decoder::resolve_path (ktl::string_view maybe_aliased_path) const
{
  if (maybe_aliased_path.empty ())
    {
      return kbl::ok (resolved_path{});
    }

  if (maybe_aliased_path[0] != '/')
    {
      if (m_aliases == nullptr)
        {
          return kbl::error (path_resolve_error::NO_ALIASES);
        }
      const auto &aliases = *m_aliases;

      const ktl::string_view alias
          = maybe_aliased_path.substr (0, maybe_aliased_path.find ('/'));
      ktl::string_view suffix = maybe_aliased_path.substr (alias.size ());
      if (!suffix.empty ())
        {
          suffix.remove_prefix (1);
        }

      for (const auto [name, value] : aliases)
        {
          if (name != alias)
            {
              continue;
            }
          const auto maybe_abs_path = value.as_string ();
          if (!maybe_abs_path.has_value () || maybe_abs_path->empty ())
            {
              return kbl::error (path_resolve_error::BAD_ALIAS);
            }
          return kbl::ok (resolved_path{
              .prefix = *maybe_abs_path,
              .suffix = suffix,
          });
        }

      return kbl::error (path_resolve_error::BAD_ALIAS);
    }

  return kbl::ok (resolved_path{ .prefix = maybe_aliased_path });
}

ktl::optional<uint64_t>
property_decoder::translate_address (uint64_t address) const
{
  if (parent () == nullptr)
    {
      return address;
    }

  const auto ranges_prop = parent ()->find_property ("ranges");
  // No more translations are possible.
  if (!ranges_prop.has_value ())
    {
      return address;
    }

  const auto ranges = ranges_prop->as_ranges (*parent ());
  // We can't translate if we fail to parse.
  if (!ranges.has_value ())
    {
      return ktl::nullopt;
    }

  if (const auto parent_address = ranges->translate_child_address (address);
      parent_address.has_value ())
    {
      return parent ()->translate_address (*parent_address);
    }

  return ktl::nullopt;
}

ktl::optional<reg_property>
reg_property::create (uint32_t num_address_cells, uint32_t num_size_cells,
                      byte_view bytes)
{
  if (num_address_cells > 2 || num_size_cells > 2)
    {
      return ktl::nullopt;
    }
  const size_t entry_bytes
      = sizeof (uint32_t)
        * static_cast<size_t> (num_address_cells + num_size_cells);
  if (entry_bytes == 0 || (bytes.size () % entry_bytes) != 0)
    {
      return ktl::nullopt;
    }
  return reg_property (bytes, num_address_cells, num_size_cells);
}

ktl::optional<reg_property>
reg_property::create (const property_decoder &decoder, byte_view bytes)
{
  if (decoder.parent () == nullptr)
    {
      return ktl::nullopt;
    }
  const auto &p = *decoder.parent ();
  return reg_property::create (
      p.num_address_cells ().value_or (REG_DEFAULT_ADDRESS_CELLS),
      p.num_size_cells ().value_or (REG_DEFAULT_SIZE_CELLS), bytes);
}

ktl::optional<ranges_property>
ranges_property::create (uint32_t num_address_cells, uint32_t num_size_cells,
                         uint32_t num_parent_address_cells, byte_view bytes)
{
  if (num_address_cells > 2 || num_size_cells > 2
      || num_parent_address_cells > 2)
    {
      return ktl::nullopt;
    }
  const size_t entry_bytes
      = sizeof (uint32_t)
        * static_cast<size_t> (num_address_cells + num_size_cells
                               + num_parent_address_cells);
  if (entry_bytes == 0 || (bytes.size () % entry_bytes) != 0)
    {
      return ktl::nullopt;
    }
  return ranges_property (bytes, num_address_cells, num_parent_address_cells,
                          num_size_cells);
}

ktl::optional<ranges_property>
ranges_property::create (const property_decoder &decoder, byte_view bytes)
{
  if (decoder.parent () == nullptr)
    {
      return ktl::nullopt;
    }
  return ranges_property::create (
      decoder.num_address_cells ().value_or (REG_DEFAULT_ADDRESS_CELLS),
      decoder.num_size_cells ().value_or (REG_DEFAULT_SIZE_CELLS),
      decoder.parent ()->num_address_cells ().value_or (
          REG_DEFAULT_ADDRESS_CELLS),
      bytes);
}

devicetree::devicetree (byte_view blob)
{
  LX_ASSERT (read_big_endian_u32 (blob).value == FDT_MAGIC);

  const uint32_t size
      = read_big_endian_u32 (blob.subspan (offsetof (fdt_header, totalsize)))
            .value;
  LX_ASSERT (size <= blob.size ());
  const byte_view fdt (blob.data (), size);

  const uint32_t struct_block_offset
      = read_big_endian_u32 (
            fdt.subspan (offsetof (fdt_header, off_dt_struct)))
            .value;
  const uint32_t struct_block_size
      = read_big_endian_u32 (
            fdt.subspan (offsetof (fdt_header, size_dt_struct)))
            .value;
  LX_ASSERT (struct_block_offset < fdt.size ());
  LX_ASSERT (fdt.size () - struct_block_offset >= struct_block_size);

  const uint8_t *struct_block_base = fdt.data () + struct_block_offset;
  const byte_view struct_block (struct_block_base, struct_block_size);
  LX_ASSERT (struct_block_size >= sizeof (uint32_t));
  LX_ASSERT (read_big_endian_u32 (
                 struct_block.subspan (struct_block_size - sizeof (uint32_t)))
                 .value
             == FDT_END);

  const uint32_t string_block_offset
      = read_big_endian_u32 (
            fdt.subspan (offsetof (fdt_header, off_dt_strings)))
            .value;
  const uint32_t string_block_size
      = read_big_endian_u32 (
            fdt.subspan (offsetof (fdt_header, size_dt_strings)))
            .value;
  LX_ASSERT (string_block_offset <= fdt.size ());
  LX_ASSERT (fdt.size () - string_block_offset >= string_block_size);

  const uint8_t *string_block_base = fdt.data () + string_block_offset;
  const ktl::string_view string_block (
      reinterpret_cast<const char *> (string_block_base), string_block_size);

  const uint32_t mem_rsvmap_offset
      = read_big_endian_u32 (
            fdt.subspan (offsetof (fdt_header, off_mem_rsvmap)))
            .value;
  LX_ASSERT (mem_rsvmap_offset <= fdt.size ());
  const uint8_t *mem_rsvmap_base = fdt.data () + mem_rsvmap_offset;
  const byte_view mem_rsvmap (mem_rsvmap_base,
                              fdt.size () - mem_rsvmap_offset);

  m_fdt = fdt;
  m_struct_block = struct_block;
  m_string_block = string_block;
  m_mem_rsvmap = mem_rsvmap;
}

byte_view
devicetree::end_of_property_block (byte_view prop) const
{
  return read_property_block (prop).tail;
}

void
devicetree::walk_tree (pre_order_node_visitor pre_order_visitor,
                       post_order_node_visitor post_order_visitor) const
{
  // |path| will point to stack-owned Nodes as we recurse.
  node_path path;
  byte_view unprocessed = m_struct_block;
  while (!unprocessed.empty ())
    {
      const auto [token, tail] = read_big_endian_u32 (unprocessed);
      unprocessed = tail;
      switch (token)
        {
        case FDT_NOP:
          break;
        case FDT_BEGIN_NODE:
          unprocessed
              = walk_subtree (unprocessed, &path, nullptr, pre_order_visitor,
                              post_order_visitor, true);
          break;
        case FDT_END:
          return;
        default:
          LX_PANIC ("unknown devicetree token: %#" PRIx32 "\n", token);
        }
    }
}

// Recursively walks a subtree and returns its unprocessed tail. It should be
// invariant that the subtree begins just after the FDT_BEGIN_NODE token.
byte_view
devicetree::walk_subtree (byte_view subtree, node_path *path,
                          property_decoder *parent,
                          pre_order_node_visitor &pre_order_visitor,
                          post_order_node_visitor &post_order_visitor,
                          bool visit) const
{
  byte_view unprocessed = subtree;

  const auto name_end
      = ktl::find (unprocessed.begin (), unprocessed.end (), 0);
  LX_ASSERT_MSG (name_end != unprocessed.end (), "unterminated node name");
  const size_t name_len
      = static_cast<size_t> (ktl::distance (unprocessed.begin (), name_end));
  const ktl::string_view name (
      reinterpret_cast<const char *> (unprocessed.data ()), name_len);

  // path borrows this stack node only until unwind_path pops it. The scope
  // guard is destroyed first, so no node reference escapes its lifetime.
#pragma GCC diagnostic push
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 13
#pragma GCC diagnostic ignored "-Wdangling-pointer"
#endif
  node current_node (name);
  path->push_back (&current_node);
  kbl::scope_exit unwind_path ([path] () { path->pop_back (); });
#pragma GCC diagnostic pop

  unprocessed = unprocessed.subspan (struct_block_align (name_len + 1));

  // Seek past all no-op tokens and properties.
  byte_view props_block = unprocessed;
  property_decoder decoder;

  while (!unprocessed.empty ())
    {
      const auto [token, tail] = read_big_endian_u32 (unprocessed);
      switch (token)
        {
        case FDT_NOP:
          unprocessed = tail;
          continue;
        case FDT_PROP:
          unprocessed = end_of_property_block (tail);
          continue;
        case FDT_END_NODE:
        default:
          break;
        }
      break;
    }

  // Recall that it is a simplifying assumption of properties that it must be
  // instantiated with a block that is either empty or that which begins just
  // after a property token.
  props_block
      = props_block.subspan (0, props_block.size () - unprocessed.size ());

  auto call = [&] (auto &&walker) { return walker (*path, decoder); };
  const bool post_visit = visit;
  if (visit)
    {
      while (!props_block.empty ())
        {
          const auto [token, tail] = read_big_endian_u32 (props_block);
          props_block = tail;
          switch (token)
            {
            case FDT_PROP:
              break;
            case FDT_END_NODE:
            default:
              continue;
            }
          break;
        }
      // Decode only this node's property block; parent decoders remain alive
      // on the recursion stack throughout the subtree walk.
      ::new (&decoder) property_decoder (
          parent, properties (props_block, m_string_block), m_aliases);
      constexpr ktl::string_view alias_node_path = "/aliases";
      if (!m_aliases.has_value () && *path == alias_node_path)
        {
          m_aliases.emplace (decoder.properties ());
        }
      visit = call (pre_order_visitor);
    }

  // Walk all subtrees of |node|.
  while (!unprocessed.empty ())
    {
      const auto [token, tail] = read_big_endian_u32 (unprocessed);
      unprocessed = tail;
      switch (token)
        {
        case FDT_NOP:
          continue;
        case FDT_BEGIN_NODE:
          unprocessed
              = walk_subtree (unprocessed, path, &decoder, pre_order_visitor,
                              post_order_visitor, visit);
          continue;
        case FDT_END_NODE:
        default:
          break;
        }
      break;
    }

  if (post_visit)
    {
      call (post_order_visitor);
    }

  return unprocessed;
}

memory_reservations::iterator
memory_reservations::begin () const
{
  iterator it;
  it.m_mem_rsvmap = m_mem_rsvmap;
  it.normalize ();
  return it;
}

using raw_rsvmap_entry = ktl::array<uint64_t, 2>;

void
memory_reservations::iterator::normalize ()
{
  constexpr raw_rsvmap_entry end_marker{};
  if (m_mem_rsvmap.size () < sizeof (raw_rsvmap_entry)
      || *reinterpret_cast<const raw_rsvmap_entry *> (m_mem_rsvmap.data ())
             == end_marker)
    {
      *this = iterator{};
    }
}

memory_reservations::iterator &
memory_reservations::iterator::operator++ ()
{
  m_mem_rsvmap = m_mem_rsvmap.subspan (sizeof (raw_rsvmap_entry));
  normalize ();
  return *this;
}

memory_reservations::value_type
memory_reservations::iterator::operator* () const
{
  const auto [start, tail] = read_big_endian_u64 (m_mem_rsvmap);
  const auto [size, rest] = read_big_endian_u64 (tail);
  (void)rest;
  return { start, size };
}

ktl::optional<status_property>
status_property::create (ktl::optional<ktl::string_view> prop_value)
{
  if (!prop_value.has_value ())
    {
      return ktl::nullopt;
    }

  // Some older firmware may use "ok" instead of "okay".
  if (*prop_value == "okay" || *prop_value == "ok")
    {
      return status_property (status::OKAY);
    }

  if (*prop_value == "disabled")
    {
      return status_property (status::DISABLED);
    }

  if (*prop_value == "fail")
    {
      return status_property (status::FAIL);
    }

  if (prop_value->starts_with ("fail-"))
    {
      return status_property (status::FAIL_WITH_CODE, prop_value->substr (5));
    }

  // Any other value is considered a bad state.
  return ktl::nullopt;
}

} // namespace devicetree
