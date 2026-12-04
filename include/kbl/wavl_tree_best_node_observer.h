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

#ifndef KBL_WAVL_TREE_BEST_NODE_OBSERVER_H
#define KBL_WAVL_TREE_BEST_NODE_OBSERVER_H

#include <lume/assert.h>

namespace kbl
{

// wavl_tree_best_node_observer
//
// Definition of a WAVLTreeObserver which helps to automate the process of
// maintaining a "best value in this subtree" invariant inside of a WAVL tree.
//
// For example, consider a set of objects, each of which has an "Priority" and
// an "Awesomeness" property.  If a user is maintaining a collection of these
// objects indexed by "Priority", they may want to be able to easily answer
// questions about the maximum "Awesomeness" of sets of objects partitioned by
// priority.  If every member in the tree also maintained a "maximum Awesomeness
// for my subtree" value, then the following questions can be easily answered.
//
// 1) What is the maximum awesomeness across all members of the tree?  This is
//    the maximum subtree awesomeness of the root node of the tree.
// 2) What is the maximum awesomeness across all members of the tree with a
//    priority > X?  This is the maximum subtree awesomeness of
//    tree.upper_bound(X) (if such a node exists).
//
// wavl_tree_best_node_observer implements all of the observer hooks needed to
// maintain such an invariant based on a set of Traits defined by the user which
// allow the wavl_tree_best_node_observer to know when one node has a "better" value
// than another node, and to access the per-node storage which holds the "best"
// value for a subtree.
//
// Traits implementations should contain the following definitions:
//
// struct Traits {
//  // TODO(johngro): When we are allowed to use C++20, make this a more formal
//  // concept definition.
//  // Returns a node's value.  In the example above, this is the node's "awesomeness".
//  static value_type get_value(const Object& node) { ... }
//
//  // Returns the current "best" value of the subtree rooted at node.
//  static value_type get_subtree_best(const Object& node) { ... }
//
//  // Compares two values, and returns true if |a| is "better" than |b|.  Otherwise false.
//  static bool compare(value_type a, value_type b) { ... }
//
//  // Assigns the value |val| to the node's subtree-best storage.
//  static void assign_best(Object& node, value_type val) { ... }
//
//  // Resets the value node's subtree-best storage.  Called when nodes are
//  // being removed from their tree.  Note that users don't _have_ to make use
//  // of this hook if they do not care about stale values being stored in their
//  // subtree-best storage.
//  static void reset_best(Object& target) { ... }
// };
//
// The Traits used for the "awesomeness" example given above might look like the
// following if "awesomeness" was expressed as a strictly positive uint32_t:
//
// struct AwesomeObj {
//   // ...
//   static constexpr uint32_t kInvalidAwesomeness = 0;
//   uint32_t priority;
//   uint32_t awesomeness;
//   uint32_t subtree_best{kInvalidAwesomeness};
// };
//
// struct MaxAwesomeTraits {
//  static uint32_t get_value(const AwesomeObj& node) { return node.awesomeness; }
//  static uint32_t get_subtree_best(const AwesomeObj& node) { return node.subtree_best; }
//  static bool compare(uint32_t a, uint32_t b) { return a > b; }
//  static void assign_best(AwesomeObj& node, uint32_t val) { node.subtree_best = val; }
//  static void reset_best(AwesomeObj& target) {
//    target.subtree_best = AwesomeObj::kInvalidAwesomeness;
//  }
// };
//
// using MaxAwesomeObserver = kbl::wavl_tree_best_node_observer<MaxAwesomeTraits>;
//
// In addition to the traits which define the "best" value to maintain,
// wavl_tree_best_node_observer has two more boolean template parameters which can
// be used to control behavior.  They are:
//
// allow_insert_or_find_collision
// allow_insert_or_replace_collision
//
// By default, both of these values are |true|.  If a collision happens during
// either an insert_or_find or an insert_or_replace operation, the "best value"
// invariant will be maintained.  On the other hand, if a user knows that they
// will never encounter collisions as a result of one or the other (or both) of
// these operations, they may set the appropriate Allow template argument to
// false, causing the wavl_tree_best_node_observer to fail a LX_DEBUG_ASSERT in the
// case that associated collision is ever encountered during operation.
//
template <typename Traits, bool allow_insert_or_find_collision = true,
          bool allow_insert_or_replace_collision = true>
struct wavl_tree_best_node_observer
{
public:
  template <typename Iter>
  static void
  record_insert (Iter node)
  {
    Traits::assign_best (*node, Traits::get_value (*node));
  }

  template <typename T, typename Iter>
  static void
  record_insert_collision (T *, Iter collision)
  {
    // |node| did not actually end up getting inserted into the tree, but all of
    // the node down until collision we updated during the descent during calls
    // to record_insert_traverse.  We need to restore the "best" invariant by
    // re-computing the proper values starting from collision, up until we reach
    // root.
    LX_DEBUG_ASSERT (allow_insert_or_find_collision);
    recompute_until_root (collision);
  }

  template <typename Iter, typename T>
  static void
  record_insert_replace (Iter node, T *replacement)
  {
    // |node| is still in the tree, but it is about to be replaced by
    // |replacement|.  Update the value of |node| to hold the value of
    // |replacement|, then propagate the value up the tree to the root (as we do
    // in the case of an erase operation).  Once  we are finished, transfer the
    // computed "best" value for |node|'s subtree over to replacement, then
    // reset the value of node (as it is just about to be removed from the tree,
    // and replaced with |replacement|).
    LX_DEBUG_ASSERT (allow_insert_or_replace_collision);
    update_best (Traits::get_value (*replacement), node);
    recompute_until_root (node.parent ());
    Traits::assign_best (*replacement, Traits::get_subtree_best (*node));
    Traits::reset_best (*node);
  }

  template <typename T, typename Iter>
  static void
  record_insert_traverse (T *node, Iter ancestor)
  {
    // If the value of |node| is better than the value of the ancestor we just
    // traversed, update the |ancestor| to hold |node|'s value.
    const auto node_val = Traits::get_value (*node);
    if (Traits::compare (node_val, Traits::get_subtree_best (*ancestor)))
      {
        Traits::assign_best (*ancestor, node_val);
      }
  }

  // Rotations are used to adjust the height of nodes that are out of balance.
  // During a rotation, the pivot takes the position of the parent, and takes over
  // storing the "best" value for the subtree, as all of the nodes in the
  // overall subtree remain the same. The original parent inherits the lr_child
  // of the pivot, potentially invalidating its new subtree and requiring an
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
  // In a right rotation, all of the relationships are reflected. However, this
  // does not affect the update logic.
  template <typename Iter>
  static void
  record_rotation (Iter pivot, Iter lr_child, Iter, Iter parent, Iter sibling)
  {
    // |pivot| is about to take |parent|'s place in the tree.  The overall
    // subtree maintains the same "best" value, so |pivot| can just take
    // |parent|'s best value..
    Traits::assign_best (*pivot, Traits::get_subtree_best (*parent));

    // The descendents of |sibling|, |lr_child|, and |rl_child| are not
    // changing, meaning that we do not need to take any action to update their
    // current best subtree values.
    //
    // |parent|, on the other hand, is becoming the root of a new subtree with
    // |sibling| and |lr_child| as its new children.  Select the new best value
    // for the subtree rooted at |parent| from these three options.
    //
    auto best = Traits::get_value (*parent);

    if (sibling)
      {
        const auto sibling_best = Traits::get_subtree_best (*sibling);
        if (Traits::compare (sibling_best, best))
          {
            best = sibling_best;
          }
      }

    if (lr_child)
      {
        const auto lr_child_best = Traits::get_subtree_best (*lr_child);
        if (Traits::compare (lr_child_best, best))
          {
            best = lr_child_best;
          }
      }

    Traits::assign_best (*parent, best);
  }

  template <typename T, typename Iter>
  static void
  record_erase (T *node, Iter invalidated)
  {
    // When a node is removed all of the ancestors become invalidated up to
    // the root. Traverse up the tree from the point of invalidation and
    // restore the subtree invariant.  Note, there will be no invalidated node
    // in the case that this was the last node removed.
    recompute_until_root (invalidated);

    // |node| is leaving the tree.  Give our Traits the opportunity to reset
    // its "best" value.
    Traits::reset_best (*node);
  }

  // Promotion/Demotion/DoubleRotation count hooks are not needed to maintain
  // our "best" invariant.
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
        update_best (Traits::get_value (*current), current);
      }
  }

  template <typename value_type, typename Iter>
  static void
  update_best (value_type value, Iter node)
  {
    if (Iter left = node.left (); left)
      {
        value_type left_best = Traits::get_subtree_best (*left);
        if (Traits::compare (left_best, value))
          {
            value = left_best;
          }
      }

    if (Iter right = node.right (); right)
      {
        value_type right_best = Traits::get_subtree_best (*right);
        if (Traits::compare (right_best, value))
          {
            value = right_best;
          }
      }

    Traits::assign_best (*node, value);
  }
};

} // namespace kbl

#endif // KBL_WAVL_TREE_BEST_NODE_OBSERVER_H
