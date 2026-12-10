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
// NodePath comparison logic for devicetree. Adapted from Zircon's
// lib/devicetree/devicetree-node-path.cc.

#include <lib/devicetree/devicetree.h>
#include <ktl/string_view.h>
#include <ktl/utility.h>
#include <lume/assert.h>

namespace devicetree
{
namespace
{

// Compare two ranges of string views pairwise. Return the first differing
// pair, or the respective end iterator for any exhausted range.
template <typename IterA, typename IterB>
ktl::pair<IterA, IterB>
compare_string_ranges (IterA start_a, IterA end_a, IterB start_b, IterB end_b)
{
  while (start_a != end_a && start_b != end_b)
    {
      if (*start_a != *start_b)
        {
          break;
        }
      ++start_a;
      ++start_b;
    }
  return { start_a, start_b };
}

} // namespace

node_path::comparison
node_path::compare_with (const resolved_path &path) const
{
  // Increment directly: string_list iterators do not provide all the member
  // types that a generic ktl::next implementation would require.
  auto next = [] (auto it) { return ++it; };

  const string_list<'/'> path_prefix = path.prefix_components ();
  const auto path_prefix_begin = path_prefix.begin ();
  const auto path_prefix_end = path_prefix.end ();

  const auto [this_prefix_it, path_prefix_it] = compare_string_ranges (
      begin (), end (), path_prefix_begin, path_prefix_end);

  // Both ranges still have components: their prefixes differ.
  if (this_prefix_it != end () && path_prefix_it != path_prefix_end)
    {
      return comparison::MISMATCH;
    }

  // This path ended before the other prefix: it is an ancestor.
  if (this_prefix_it == end () && path_prefix_it != path_prefix_end)
    {
      if (next (path_prefix_it) == path_prefix_end && path.suffix.empty ())
        {
          return comparison::PARENT;
        }
      return comparison::INDIRECT_ANCESTOR;
    }

  const string_list<'/'> path_suffix = path.suffix_components ();
  const auto path_suffix_begin = path_suffix.begin ();
  const auto path_suffix_end = path_suffix.end ();
  const auto [this_suffix_it, path_suffix_it] = compare_string_ranges (
      this_prefix_it, end (), path_suffix_begin, path_suffix_end);

  // Equal prefixes can still be followed by differing suffix components.
  if (this_suffix_it != end () && path_suffix_it != path_suffix_end)
    {
      return comparison::MISMATCH;
    }

  // This path ended before the other suffix: again it is an ancestor.
  if (this_suffix_it == end () && path_suffix_it != path_suffix_end)
    {
      if (next (path_suffix_it) == path_suffix_end)
        {
          return comparison::PARENT;
        }
      return comparison::INDIRECT_ANCESTOR;
    }

  // The other path ended first: this path is its descendant.
  if (this_suffix_it != end () && path_suffix_it == path_suffix_end)
    {
      if (next (this_suffix_it) == end ())
        {
          return comparison::CHILD;
        }
      return comparison::INDIRECT_DESCENDENT;
    }

  return comparison::EQUAL;
}

node_path::comparison
node_path::compare_with (ktl::string_view path) const
{
  LX_ASSERT (path.empty () || path[0] == '/');
  return compare_with (resolved_path{ .prefix = path });
}

} // namespace devicetree
