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

#ifndef KBL_INTRUSIVE_WAVL_TREE_INTERNAL_H
#define KBL_INTRUSIVE_WAVL_TREE_INTERNAL_H

#include <kbl/intrusive_container_utils.h>
#include <stdint.h>

namespace kbl
{

namespace tests
{
namespace intrusive_containers
{
// Fwd decl of sanity checker class used by tests.
class wavl_tree_checker;

// Definition of the default (no-op) observer.
//
// Observers are used by the test framework to record the number of insert,
// erase, rank-promote, rank-demote and rotation operations performed during
// usage.  The default_wavl_tree_observer does nothing and should fall out of the
// code during template expansion.
//
// Observers may also be used to maintain additional application-specific per-
// node invariants. For example, maintaining subtree min/max values is useful
// for multikey partition searching.
//
// Note: Records of promotions and demotions are used by tests to demonstrate
// that the computational complexity of insert/erase rebalancing is amortized
// constant.  Promotions and demotions which are side effects of the rotation
// phase of rebalancing are considered to be part of the cost of rotation and
// are not tallied in the overall promote/demote accounting.
//
struct default_wavl_tree_observer
{
  // Invoked on the newly inserted node before rebalancing.
  template <typename Iter>
  static void
  record_insert (Iter)
  {
  }

  // Invoked on the node to be inserted and each ancestor node while traversing
  // the tree to find the initial insertion point.
  template <typename T, typename Iter>
  static void
  record_insert_traverse (T *, Iter)
  {
  }

  // Invoked on the node to be inserted and the colliding node with the same
  // key, during an insert_or_find operation. This method is mutually exclusive
  // with record_insert_replace, only one or the other is invoked during an
  // insert operation.
  template <typename T, typename Iter>
  static void
  record_insert_collision (T *, Iter)
  {
  }

  // Invoked on an existing node and its replacement, before swapping the
  // replacement into the tree, during an insert_or_replace operation. This
  // method is mutually exclusive with record_insert_collision, only one or the
  // other is invoked during an insert operation.
  template <typename Iter, typename T>
  static void
  record_insert_replace (Iter, T *)
  {
  }

  // Invoked after each promotion during post-insert rebalancing.
  static void
  record_insert_promote ()
  {
  }

  // Invoked after a single rotation during post-insert rebalancing.
  static void
  record_insert_rotation ()
  {
  }

  // Invoked after a double rotation during post-insert rebalancing.
  static void
  record_insert_double_rotation ()
  {
  }

  // Invoked on the pivot node, its parent, children, and sibling before a
  // rotation, just before updating the pointers in the relevant nodes. The
  // chirality of the children and sibling is relative to the direction of
  // rotation. The direction of rotation can be determined by comparing these
  // arguments with the values returned by the left() and right() iterator
  // methods of the pivot or parent arguments.
  //
  // The following diagrams the relationship of the nodes in a left rotation:
  //
  //             pivot                          parent                             |
  //            /     \                         /    \                             |
  //        parent  rl_child  <-----------  sibling  pivot                         |
  //        /    \                                   /   \                         |
  //   sibling  lr_child                       lr_child  rl_child                  |
  //
  // In a right rotation, all of the relationships are reflected. However, the
  // left() and right() iterator methods of each node return unreflected values.
  //
  template <typename Iter>
  static void
  record_rotation (Iter, Iter, Iter, Iter, Iter)
  {
  }

  // Invoked on the node to be erased and the node in the tree where the
  // augmented invariants become invalid, leading up to the root. Called just
  // after updating the pointers in the relevant nodes, but before rebalancing.
  //
  // The following diagrams the relationship of the erased and invalidated
  // nodes:
  //
  //        root                                                                   |
  //       /    \                                                                  |
  //      A      B    <---- Invalidated starting here on up to the root            |
  //     / \    / \                                                                |
  //    C   D  E   F  <---- Erased node                                            |
  //
  // When the node to be erased has two children, it is first swapped with the
  // leftmost child of the righthand subtree. In this case the invalidated node
  // is the parent of the original leftmost child of the righthand subtree, as
  // this is the deepest node to change after erasure.
  //
  //        root                       root                                        |
  //       /    \                     /    \                                       |
  //      A      B                   A      B                                      |
  //     / \    / \                 / \    / \                                     |
  //    C   D  E   F  <--+         C   D  E   H    <---- Invalidated starting here |
  //              / \    | swap              / \                                   |
  //             G   H <-+                  G   F  <---- Erased node               |
  //
  template <typename T, typename Iter>
  static void
  record_erase (T *, Iter)
  {
  }

  // Invoked after each demotion during post-erase rebalancing.
  static void
  record_erase_demote ()
  {
  }

  // Invoked after each single rotation during post-erase rebalancing.
  static void
  record_erase_rotation ()
  {
  }

  // Invoked after each double rotation during post-erase rebalancing.
  static void
  record_erase_double_rotation ()
  {
  }

  template <typename TreeType>
  static void
  verify_rank_rule (const TreeType &, typename TreeType::raw_ptr_type)
  {
  }

  template <typename TreeType>
  static void
  verify_balance (const TreeType &, uint64_t)
  {
  }
};

} // namespace intrusive_containers
} // namespace tests

using default_wavl_tree_rank_type = bool;

// Prototypes for the WAVL tree node state.  By default, we just use a bool to
// record the rank parity of a node.  During testing, however, we actually use a
// specialized version of the node state in which the rank is stored as an
// int32_t so that extra sanity checks can be made during balance testing.
//
// Note: All of the data members are stored in the node state base, as are the
// helper methods is_valid and in_container.  Only the rank manipulation methods
// are in the derived wavl_tree_node_state class.  This is to ensure that the
// wavl_tree_node_state<> struct is a "standard layout type" which allows objects
// which include a wavl_tree_node_state<> to be standard layout types, provided
// that they follow all of the other rules as well.
//
template <typename ptr_type, node_options Options,
          typename RankType> // Fwd decl
struct wavl_tree_node_state_base;
template <typename ptr_type, node_options Options = node_options::NONE,
          typename RankType = default_wavl_tree_rank_type> // Partial spec
struct wavl_tree_node_state;

template <typename ptr_type, node_options Options>
struct wavl_tree_node_state<ptr_type, Options, int32_t>
    : public wavl_tree_node_state_base<ptr_type, Options, int32_t>
{
  bool
  rank_parity () const
  {
    return ((this->m_rank & 0x1) != 0);
  }
  void
  promote_rank ()
  {
    this->m_rank += 1;
  }
  void
  double_promote_rank ()
  {
    this->m_rank += 2;
  }
  void
  demote_rank ()
  {
    this->m_rank -= 1;
  }
  void
  double_demote_rank ()
  {
    this->m_rank -= 2;
  }
};

} // namespace kbl

#endif // KBL_INTRUSIVE_WAVL_TREE_INTERNAL_H
