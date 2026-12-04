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

#ifndef KBL_WAVL_TREE_AUGMENTED_INVARIANT_OBSERVER_H
#define KBL_WAVL_TREE_AUGMENTED_INVARIANT_OBSERVER_H

#include <lume/assert.h>

namespace kbl
{

// wavl_tree_augmented_invariant_observer
//
// Definition of a WAVLTreeObserver which helps to automate the process of maintaining augmented
// invariants inside of a WAVL tree.
//
// Traits implementations should contain the following definitions:
//
// struct Traits {
//  // Returns the invariant value for the given node.
//  static SubtreeValueType get_node_value(const Object& node) { ... }
//
//  // Returns the invariant value for the given node's subtree.
//  static SubtreeValueType get_subtree_value(const Object& node) { ... }
//
//  // Combines subtree and node invariant values to produce a new subtree invariant value.
//  static SubtreeValueType combine_values(SubtreeValueType a, SubtreeValueType b) { ... }
//
//  // Sets the node's subtree invariant value.
//  static void set_subtree_value(Object& node, SubtreeValueType val) { ... }
//
//  // Resets the node's subtree invariant value.
//  static void reset_subtree_value(Object& target) { ... }
// };
//
// In addition to the traits which define the value to maintain, wavl_tree_augmented_invariant_observer
// has two more boolean template parameters which can be used to control behavior:
//
// allow_insert_or_find_collision
// allow_insert_or_replace_collision
//
// By default, both of these values are true. If a collision happens during either an insert_or_find
// or an insert_or_replace operation, the subtree invariant will be maintained.  On the other hand,
// if a user knows that they will never encounter collisions as a result of one or the other (or
// both) of these operations, they may set the appropriate Allow template argument to false, causing
// the wavl_tree_augmented_invariant_observer to fail a LX_DEBUG_ASSERT in the case that associated
// collision is ever encountered during operation.
//
template <typename Traits, bool allow_insert_or_find_collision = true,
          bool allow_insert_or_replace_collision = true>
struct wavl_tree_augmented_invariant_observer
{
public:
  // Initializes the subtree value of the node when it is first inserted as a leaf.
  template <typename Iter>
  static void
  record_insert (Iter node)
  {
    Traits::set_subtree_value (*node, Traits::get_node_value (*node));
  }

  // Updates the subtree value of an ancestor node as it is traversed during insertion.
  template <typename T, typename Iter>
  static void
  record_insert_traverse (T *node, Iter ancestor)
  {
    const auto node_value = Traits::get_node_value (*node);
    const auto ancestor_subtree_value = Traits::get_subtree_value (*ancestor);
    const auto combined_value
        = Traits::combine_values (ancestor_subtree_value, node_value);
    Traits::set_subtree_value (*ancestor, combined_value);
  }

  // Fixes invalid invariants in nodes traversed along the path to the colliding node when a node is
  // not inserted into the tree due to the collision.
  template <typename T, typename Iter>
  static void
  record_insert_collision (T *, Iter collision)
  {
    LX_DEBUG_ASSERT (allow_insert_or_find_collision);
    recompute_until_root (collision);
  }

  // The node is still in the tree and is about to be replaced by replacement. Temporarily update
  // the value of node to the value of the replacement, then propagate the value up the tree to the
  // root and transfer the computed invariant value for the node's subtree over to the
  // replacement.

  // Fixes invalid invariants in nodes traversed along the path to the colliding node when a node is
  // replaced in the tree due to the collision.
  template <typename Iter, typename T>
  static void
  record_insert_replace (Iter node, T *replacement)
  {
    LX_DEBUG_ASSERT (allow_insert_or_replace_collision);
    // The node is still in the tree and will be swapped out with replacement after this hook
    // returns. Set node to the value of the replacement so that the effect of the node's removal
    // can be propagated up the tree.
    update_subtree_value (Traits::get_node_value (*replacement), node);
    recompute_until_root (node.parent ());

    // copy the updated values to the replacement and reset the node.
    Traits::set_subtree_value (*replacement,
                               Traits::get_subtree_value (*node));
    Traits::reset_subtree_value (*node);
  }

  // Rotations are used to adjust the height of nodes that are out of balance. During a rotation,
  // the pivot takes the position of the parent, and takes over storing the invariant value for the
  // subtree, as all of the nodes in the overall subtree remain the same. The original parent
  // inherits the lr_child of the pivot, potentially invalidating its new subtree and requiring an
  // update.
  //
  // The following diagrams the relationship of the nodes in a left rotation:
  //
  //           ::After::                      ::Before::                           |
  //                                                                               |
  //             pivot                          parent                             |
  //            /     \                         /    \                             |
  //        parent  rl_child  <-----------  sibling  pivot                         |
  //        /    \                                   /   \                         |
  //   sibling  lr_child                       lr_child  rl_child                  |
  //
  // In a right rotation, all of the relationships are reflected. However, this does not affect the
  // update logic.
  template <typename Iter>
  static void
  record_rotation (Iter pivot, Iter lr_child, Iter, Iter parent, Iter sibling)
  {
    // The overall subtree value does not change as pivot node assumes the position of the parent
    // node.
    Traits::set_subtree_value (*pivot, Traits::get_subtree_value (*parent));

    // Update the parent node subtree state to reflect the new descendent nodes, sibling and
    // lr_child.
    auto parent_value = Traits::get_node_value (*parent);

    if (sibling)
      {
        const auto sibling_subtree_value
            = Traits::get_subtree_value (*sibling);
        parent_value
            = Traits::combine_values (sibling_subtree_value, parent_value);
      }

    if (lr_child)
      {
        const auto lr_child_subtree_value
            = Traits::get_subtree_value (*lr_child);
        parent_value
            = Traits::combine_values (lr_child_subtree_value, parent_value);
      }

    Traits::set_subtree_value (*parent, parent_value);
  }

  // Restores the subtree values of the invalidated ancestors from the point of removal up to the
  // root node.
  template <typename T, typename Iter>
  static void
  record_erase (T *node, Iter invalidated)
  {
    recompute_until_root (invalidated);
    Traits::reset_subtree_value (*node);
  }

  // Promotion/Demotion/DoubleRotation count hooks are not needed to maintain subtree invariants.
  static void
  record_insert_promote ()
  {
  }
  static void
  record_insert_rotation ()
  {
  }
  static void
  record_insert_double_rotation ()
  {
  }
  static void
  record_erase_demote ()
  {
  }
  static void
  record_erase_rotation ()
  {
  }
  static void
  record_erase_double_rotation ()
  {
  }

private:
  template <typename Iter>
  static void
  recompute_until_root (Iter current)
  {
    for (; current; current = current.parent ())
      {
        update_subtree_value (Traits::get_node_value (*current), current);
      }
  }

  template <typename value_type, typename Iter>
  static void
  update_subtree_value (value_type value, Iter node)
  {
    if (Iter left = node.left (); left)
      {
        const auto left_subtree_value = Traits::get_subtree_value (*left);
        value = Traits::combine_values (left_subtree_value, value);
      }

    if (Iter right = node.right (); right)
      {
        const auto right_subtree_value = Traits::get_subtree_value (*right);
        value = Traits::combine_values (right_subtree_value, value);
      }

    Traits::set_subtree_value (*node, value);
  }
};

} // namespace kbl

#endif // KBL_WAVL_TREE_AUGMENTED_INVARIANT_OBSERVER_H
