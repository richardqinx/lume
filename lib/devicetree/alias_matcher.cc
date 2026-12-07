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
// Built-in /aliases matcher for devicetree::match().
// Adapted from Zircon's lib/devicetree/alias-matcher.cc.

#include <lib/devicetree/devicetree.h>
#include <lib/devicetree/internal/matcher.h>
#include <lib/devicetree/matcher.h>
#include <ktl/string_view.h>
#include <stdio.h>

namespace devicetree
{
namespace internal
{
namespace
{

constexpr ktl::string_view ALIAS_NODE = "/aliases";

} // namespace

scan_state
alias_matcher::on_node (const node_path &path, const property_decoder &)
{
  switch (path.compare_with (ALIAS_NODE))
    {
    case node_path::comparison::PARENT:
    case node_path::comparison::INDIRECT_ANCESTOR:
      return scan_state::ACTIVE;
    case node_path::comparison::EQUAL:
      return scan_state::DONE;
    case node_path::comparison::MISMATCH:
    case node_path::comparison::CHILD:
    case node_path::comparison::INDIRECT_DESCENDENT:
      return scan_state::DONE_WITH_SUBTREE;
    }
  __builtin_unreachable ();
}

scan_state
alias_matcher::on_subtree (const node_path &)
{
  return scan_state::ACTIVE;
}

scan_state
alias_matcher::on_scan ()
{
  return scan_state::DONE;
}

void
alias_matcher::on_error (ktl::string_view err)
{
  printf ("%.*s\n", static_cast<int> (err.length ()), err.data ());
}

} // namespace internal
} // namespace devicetree
