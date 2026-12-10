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
// Common node-state base enforcing node_options copy/move policies.
// Adapted from Zircon's fbl/intrusive_container_node_utils.h.

#ifndef KBL_INTRUSIVE_CONTAINER_NODE_UTILS_H
#define KBL_INTRUSIVE_CONTAINER_NODE_UTILS_H

#include <kbl/intrusive_container_utils.h>
#include <lume/assert.h>

namespace kbl
{
namespace detail
{

// Enforce the node_options policy without copying the derived node's links.
// A newly constructed node starts unlinked; assignment preserves membership.
template <typename DerivedType> struct common_node_state_base
{
  static constexpr bool NODE_COPY_SUPPORTED
      = (DerivedType::NODE_OPTIONS
         & (node_options::ALLOW_COPY
            | node_options::ALLOW_COPY_FROM_CONTAINER));
  static constexpr bool NODE_MOVE_SUPPORTED
      = (DerivedType::NODE_OPTIONS
         & (node_options::ALLOW_MOVE
            | node_options::ALLOW_MOVE_FROM_CONTAINER));
  static constexpr bool NODE_COPY_FROM_CONTAINER_SUPPORTED
      = (DerivedType::NODE_OPTIONS & node_options::ALLOW_COPY_FROM_CONTAINER);
  static constexpr bool NODE_MOVE_FROM_CONTAINER_SUPPORTED
      = (DerivedType::NODE_OPTIONS & node_options::ALLOW_MOVE_FROM_CONTAINER);

  constexpr common_node_state_base () noexcept = default;
  ~common_node_state_base () = default;

  // Copy construction requires ALLOW_COPY or ALLOW_COPY_FROM_CONTAINER.
  // Unless the latter is set, copying a linked source asserts.  If debug
  // assertions are disabled, the new node still starts default-constructed
  // and unlinked; the source's container state is never copied.
  common_node_state_base (const common_node_state_base &other)
      : common_node_state_base ()
  {
    static_assert (
        NODE_COPY_SUPPORTED,
        "Node does not allow copy construction; add node_options::ALLOW_COPY "
        "or node_options::ALLOW_COPY_FROM_CONTAINER if appropriate");
    if constexpr (!NODE_COPY_FROM_CONTAINER_SUPPORTED)
      {
        LX_DEBUG_ASSERT (
            !(static_cast<const DerivedType &> (other)).in_container ());
      }
  }

  // Copy assignment requires the same opt-in.  Without
  // ALLOW_COPY_FROM_CONTAINER, neither source nor destination may be linked.
  // Regardless of the option or debug-assert configuration, the operation
  // leaves both nodes' membership unchanged to avoid corrupting a container.
  common_node_state_base &
  operator= (const common_node_state_base &other)
  {
    static_assert (
        NODE_COPY_SUPPORTED,
        "Node does not allow copy assignment; add node_options::ALLOW_COPY "
        "or node_options::ALLOW_COPY_FROM_CONTAINER if appropriate");
    if constexpr (!NODE_COPY_FROM_CONTAINER_SUPPORTED)
      {
        LX_DEBUG_ASSERT (
            !(static_cast<const DerivedType &> (*this)).in_container ());
        LX_DEBUG_ASSERT (
            !(static_cast<const DerivedType &> (other)).in_container ());
      }
    // Keep container membership unmodified.
    return *this;
  }

  // Move construction and assignment follow the corresponding copy rules,
  // using ALLOW_MOVE / ALLOW_MOVE_FROM_CONTAINER.  Neither operation changes
  // the source's links, and assignment never changes the destination's links.
  common_node_state_base (common_node_state_base &&other) noexcept
      : common_node_state_base ()
  {
    static_assert (
        NODE_MOVE_SUPPORTED,
        "Node does not allow move construction; add node_options::ALLOW_MOVE "
        "or node_options::ALLOW_MOVE_FROM_CONTAINER if appropriate");
    if constexpr (!NODE_MOVE_FROM_CONTAINER_SUPPORTED)
      {
        LX_DEBUG_ASSERT (
            !(static_cast<const DerivedType &> (other)).in_container ());
      }
  }

  common_node_state_base &
  operator= (common_node_state_base &&other) noexcept
  {
    static_assert (
        NODE_MOVE_SUPPORTED,
        "Node does not allow move assignment; add node_options::ALLOW_MOVE "
        "or node_options::ALLOW_MOVE_FROM_CONTAINER if appropriate");
    if constexpr (!NODE_MOVE_FROM_CONTAINER_SUPPORTED)
      {
        LX_DEBUG_ASSERT (
            !(static_cast<const DerivedType &> (*this)).in_container ());
        LX_DEBUG_ASSERT (
            !(static_cast<const DerivedType &> (other)).in_container ());
      }
    // Keep container membership unmodified.
    return *this;
  }
};

} // namespace detail
} // namespace kbl

#endif // KBL_INTRUSIVE_CONTAINER_NODE_UTILS_H
