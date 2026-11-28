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

template <typename DerivedType>
struct common_node_state_base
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
