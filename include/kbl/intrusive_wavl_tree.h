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

#ifndef KBL_INTRUSIVE_WAVL_TREE_H
#define KBL_INTRUSIVE_WAVL_TREE_H

#include <kbl/intrusive_container_node_utils.h>
#include <kbl/intrusive_container_utils.h>
#include <kbl/intrusive_pointer_traits.h>
#include <kbl/intrusive_wavl_tree_internal.h>
#include <stddef.h>
#include <ktl/algorithm.h>
#include <ktl/iterator.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>

// Implementation Notes:
//
// wavl_tree<> is an implementation of a "Weak AVL" tree; a self
// balancing binary search tree whose rebalancing algorithm was
// originally described in
//
// Bernhard Haeupler, Siddhartha Sen, and Robert E. Tarjan. 2015.
// Rank-Balanced Trees. ACM Trans. Algorithms 11, 4, Article 30 (June 2015), 26 pages.
// DOI=http://dx.doi.org/10.1145/2689412
//
// See also
// https://en.wikipedia.org/wiki/WAVL_tree
// http://sidsen.azurewebsites.net/papers/rb-trees-talg.pdf
//
// wavl_tree<>s, like hash_tables, are associative containers and support all of
// the same key-centric operations (such as find() and insert_or_find()) that
// hash_tables support.
//
// Additionally, wavl_trees are internally ordered by key (unlike hash_tables
// which are un-ordered). Iteration forwards or backwards runs in amortized
// constant time, but in O(log N) time in an individual worst case. Forward
// iteration enumerates elements in monotonically increasing order (as
// defined by the key_traits::less_than operation).
//
// Two additional operations are supported because of the ordered nature of a
// wavl_tree:
// upper_bound(key): Finds the element (E) in the tree such that E.key > key.
// lower_bound(key): Finds the element (E) in the tree such that E.key >= key.
//
// The worst depth of a WAVL tree depends on whether or not the tree has ever
// been subject to erase operations.
// ++ If the tree has seen only insert operations, the worst case depth of the
//    tree is log_phi(N), where phi is the golden ratio. This is the same bound
//    as that of an AVL tree.
// ++ If the tree has seen erase operations in addition to insert operations,
//    the worst case depth of the tree is 2*log_2(N). This is the same bound as
//    a Red-Black tree.
//
// Insertion runs in O(log N) time; finding the location takes O(log N) time
// while post-insert rebalancing runs in amortized constant time.
//
// Erase-by-key runs in O(log N) time; finding the node to erase takes O(log N)
// time while post-erase rebalancing runs in amortized constant time.
//
// Because of the intrusive nature of the container, direct-erase operations
// (where the reference to the element to be erased is already known) run in
// amortized constant time.
//
namespace kbl
{

namespace tests
{
namespace intrusive_containers
{
class wavl_tree_checker;
class wavl_balance_test_observer;
} // namespace intrusive_containers
} // namespace tests

template <typename ptr_type_param, node_options Options, typename RankType>
struct wavl_tree_node_state_base
    : public detail::common_node_state_base<
          wavl_tree_node_state_base<ptr_type_param, Options, RankType>>
{
private:
  using base = detail::common_node_state_base<
      wavl_tree_node_state_base<ptr_type_param, Options, RankType>>;

public:
  using ptr_type = ptr_type_param;
  using ptr_traits = detail::container_ptr_traits<ptr_type_param>;
  static constexpr node_options NODE_OPTIONS = Options;

  wavl_tree_node_state_base () = default;

  ~wavl_tree_node_state_base ()
  {
    LX_DEBUG_ASSERT (is_valid ());
    if constexpr (!(NODE_OPTIONS & kbl::node_options::ALLOW_CLEAR_UNSAFE))
      {
        LX_DEBUG_ASSERT (!in_container ());
      }
  }

  bool
  is_valid () const
  {
    return (m_parent || (!m_parent && !m_left && !m_right));
  }
  bool
  in_container () const
  {
    return (m_parent != nullptr);
  }

  // Defer to common_node_state_base for enforcement of the various copy/move
  // rules.  Make sure, however, that we explicitly do not allow our own default
  // construction/assignment operators change anything about our state.
  wavl_tree_node_state_base (const wavl_tree_node_state_base &other)
      : base (other)
  {
  }
  wavl_tree_node_state_base &
  operator= (const wavl_tree_node_state_base &other)
  {
    this->base::operator= (other);
    return *this;
  }
  wavl_tree_node_state_base (wavl_tree_node_state_base &&other) noexcept
      : base (ktl::move (other))
  {
  }
  wavl_tree_node_state_base &
  operator= (wavl_tree_node_state_base &&other) noexcept
  {
    this->base::operator= (ktl::move (other));
    return *this;
  }

protected:
  template <typename, typename, typename, typename, size_order, typename,
            typename>
  friend class wavl_tree;
  friend class tests::intrusive_containers::wavl_tree_checker;
  friend class tests::intrusive_containers::wavl_balance_test_observer;

  typename ptr_traits::raw_ptr_type m_parent = nullptr;
  typename ptr_traits::raw_ptr_type m_left = nullptr;
  typename ptr_traits::raw_ptr_type m_right = nullptr;
  RankType m_rank{};
};

template <typename ptr_type_param, node_options Options>
struct wavl_tree_node_state<ptr_type_param, Options,
                            default_wavl_tree_rank_type>
    : public wavl_tree_node_state_base<ptr_type_param, Options,
                                       default_wavl_tree_rank_type>
{
  wavl_tree_node_state () = default;

  // Defer to wavl_tree_node_state_base for enforcement of the various copy/move rules.
  wavl_tree_node_state (const wavl_tree_node_state &) = default;
  wavl_tree_node_state &operator= (const wavl_tree_node_state &) = default;
  wavl_tree_node_state (wavl_tree_node_state &&) = default;
  wavl_tree_node_state &operator= (wavl_tree_node_state &&) = default;

  bool
  rank_parity () const
  {
    return this->m_rank;
  }
  void
  promote_rank ()
  {
    this->m_rank = !this->m_rank;
  }
  void
  double_promote_rank ()
  {
  }
  void
  demote_rank ()
  {
    this->m_rank = !this->m_rank;
  }
  void
  double_demote_rank ()
  {
  }
};

template <typename ptr_type, node_options Options, typename tag_type>
struct wavl_tree_containable;

template <typename ptr_type_param, typename tag_type_param>
struct default_wavl_tree_traits
{
private:
  using value_type =
      typename detail::container_ptr_traits<ptr_type_param>::value_type;

public:
  using ptr_type = ptr_type_param;
  using tag_type = tag_type_param;
  using ptr_traits = detail::container_ptr_traits<ptr_type_param>;

  static auto &
  node_state (typename ptr_traits::ref_type obj)
  {
    if constexpr (ktl::is_same_v<tag_type, default_object_tag>)
      {
        return obj.m_wavl_node_state;
      }
    else
      {
        return obj.template get_containable_by_tag<tag_type> ()
            .m_wavl_node_state;
      }
  }

  using node_state_type
      = ktl::decay_t<ktl::invoke_result_t<decltype (node_state),
                                          typename ptr_traits::ref_type>>;
};

template <typename ptr_type_param, node_options Options = node_options::NONE,
          typename tag_type_param = default_object_tag>
struct wavl_tree_containable
{
public:
  using ptr_type = ptr_type_param;
  using tag_type = tag_type_param;

  bool
  in_container () const
  {
    using node = wavl_tree_containable<ptr_type, Options, tag_type>;
    return node::m_wavl_node_state.in_container ();
  }

private:
  friend default_wavl_tree_traits<ptr_type, tag_type>;
  wavl_tree_node_state<ptr_type, Options, default_wavl_tree_rank_type>
      m_wavl_node_state;
};

template <typename key_type_param, typename ptr_type_param,
          typename key_traits_param = default_keyed_object_traits<
              key_type_param, typename detail::container_ptr_traits<
                                  ptr_type_param>::value_type>,
          typename tag_type_param = default_object_tag,
          size_order list_size_order_param = size_order::CONSTANT,
          typename node_traits_param
          = default_wavl_tree_traits<ptr_type_param, tag_type_param>,
          typename observer_param
          = tests::intrusive_containers::default_wavl_tree_observer>
class wavl_tree
{
private:
  // Private fwd decls of the iterator implementation.
  template <typename IterTraits> class iterator_impl;
  struct iterator_traits;
  struct const_iterator_traits;

public:
  // Aliases used to reduce verbosity and expose types/traits to tests
  static constexpr size_order LIST_SIZE_ORDER = list_size_order_param;
  using key_type = key_type_param;
  using ptr_type = ptr_type_param;
  using key_traits = key_traits_param;
  using tag_type = tag_type_param;
  using node_traits = node_traits_param;
  using observer = observer_param;

  using ptr_traits = detail::container_ptr_traits<ptr_type>;
  using raw_ptr_type = typename ptr_traits::raw_ptr_type;
  using value_type = typename ptr_traits::value_type;
  using ref_type = typename ptr_traits::ref_type;
  using container_type
      = wavl_tree<key_type_param, ptr_type_param, key_traits_param,
                  tag_type_param, list_size_order_param, node_traits_param,
                  observer_param>;
  using checker_type = ::kbl::tests::intrusive_containers::wavl_tree_checker;

  // Declarations of the standard iterator types.
  using iterator = iterator_impl<iterator_traits>;
  using const_iterator = iterator_impl<const_iterator_traits>;

  // WAVL Trees support amortized constant erase.  Technically, the worst case
  // for any individual erase operation involves O(log) demotions, followed by
  // a double rotation operation.  Given D total erase operations, however,
  // the maximum number of operations (demotions + rotations) is 2*D, given
  // the amortized constant erase time.
  //
  static constexpr bool SUPPORTS_CONSTANT_ORDER_ERASE = true;
  static constexpr bool SUPPORTS_CONSTANT_ORDER_SIZE
      = (LIST_SIZE_ORDER == size_order::CONSTANT);
  static constexpr bool IS_ASSOCIATIVE = true;
  static constexpr bool IS_SEQUENCED = false;

  // Default construction gives an empty tree.
  wavl_tree () noexcept
  {
    using node_state_type = detail::node_state_t<node_traits, ref_type>;

    // Make certain that the type of pointer we are expected to manage matches
    // the type of pointer that our Node type expects to manage.
    static_assert (
        ktl::is_same_v<ptr_type, typename node_state_type::ptr_type>,
        "wavl_tree's pointer type must match its Node's pointerType");

    // wavl_tree does not currently support direct remove-from-container.
    static_assert (
        !(node_state_type::NODE_OPTIONS
          & node_options::ALLOW_REMOVE_FROM_CONTAINER),
        "wavl_tree does not support nodes which allow remove_from_container.");
  }

  // Rvalue construction is permitted, but will result in the move of the tree
  // contents from one instance of the list to the other (even for unmanaged
  // pointers)
  wavl_tree (wavl_tree &&other_tree) noexcept : wavl_tree ()
  {
    swap (other_tree);
  }

  // Rvalue assignment is permitted for managed trees, and when the target is
  // an empty tree of unmanaged pointers.  Like Rvalue construction, it will
  // result in the move of the source contents to the destination.
  wavl_tree &
  operator= (wavl_tree &&other_tree) noexcept
  {
    LX_DEBUG_ASSERT (ptr_traits::IS_MANAGED || is_empty ());

    clear ();
    swap (other_tree);

    return *this;
  }

  ~wavl_tree ()
  {
    // It is considered an error to allow a tree of unmanaged pointers to
    // destruct of there are still elements in it.  Managed pointer trees
    // will automatically release their references to their elements.
    LX_DEBUG_ASSERT (ptr_traits::IS_MANAGED || is_empty ());
    clear ();
  }

  // Standard begin/end, cbegin/cend iterator accessors.
  iterator
  begin ()
  {
    return iterator (m_left_most);
  }
  const_iterator
  begin () const
  {
    return const_iterator (m_left_most);
  }
  const_iterator
  cbegin () const
  {
    return const_iterator (m_left_most);
  }

  iterator
  end ()
  {
    return iterator (sentinel ());
  }
  const_iterator
  end () const
  {
    return const_iterator (sentinel ());
  }
  const_iterator
  cend () const
  {
    return const_iterator (sentinel ());
  }

  // Iterator accessors to the root node.
  iterator
  root ()
  {
    return is_empty () ? end () : iterator (m_root);
  }
  const_iterator
  root () const
  {
    return is_empty () ? cend () : const_iterator (m_root);
  }
  const_iterator
  croot () const
  {
    return is_empty () ? cend () : const_iterator (m_root);
  }

  // make_iterator : Construct an iterator out of a pointer to an object.
  iterator
  make_iterator (value_type &obj)
  {
    LX_DEBUG_ASSERT (node_traits::node_state (obj).in_container ());
    return iterator (&obj);
  }
  const_iterator
  make_iterator (const value_type &obj) const
  {
    LX_DEBUG_ASSERT (node_traits::node_state (const_cast<value_type &> (obj))
                         .in_container ());
    return const_iterator (&const_cast<value_type &> (obj));
  }

  // materialize_iterator : Construct an iterator out of a pointer to an object,
  // without a reference to the container.
  //
  // USE WITH CAUTION: The caller is responsible for ensuring it is safe to
  // access the container when using this iterator. In particular, static lock
  // analysis will not detect access without holding the required locks guarding
  // the container.
  static iterator
  materialize_iterator (value_type &obj)
  {
    LX_DEBUG_ASSERT (node_traits::node_state (obj).in_container ());
    return iterator (&obj);
  }
  static const_iterator
  materialize_iterator (const value_type &obj)
  {
    LX_DEBUG_ASSERT (node_traits::node_state (const_cast<value_type &> (obj))
                         .in_container ());
    return const_iterator (&const_cast<value_type &> (obj));
  }

  // is_empty : True if the tree has at least one element in it, false otherwise.
  bool
  is_empty () const
  {
    return m_root == nullptr;
  }

  // front
  //
  // Return a reference to the element at the front of the list without
  // removing it.  It is an error to call front on an empty list.
  typename ptr_traits::ref_type
  front ()
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_left_most));
    return *m_left_most;
  }

  typename ptr_traits::const_ref_type
  front () const
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_left_most));
    return *m_left_most;
  }

  // back
  //
  // Return a reference to the element at the back of the list without
  // removing it.  It is an error to call back on an empty list.
  typename ptr_traits::ref_type
  back ()
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_right_most));
    return *m_right_most;
  }

  typename ptr_traits::const_ref_type
  back () const
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_right_most));
    return *m_right_most;
  }

  void
  insert (const ptr_type &ptr)
  {
    insert (ptr_type (ptr));
  }
  void
  insert (
      ptr_type
          &&ptr) // NOLINT(cppcoreguidelines-rvalue-reference-param-not-moved)
  {
    internal_insert (ptr);
  }

  // insert or find
  //
  // Insert the object pointed to by ptr if it is not already in the
  // tree, or find the object that the ptr collided with instead.
  //
  // @param ptr A pointer to the new object to insert.
  // @param iter An optional out parameter pointer to an iterator which
  // will reference either the newly inserted item, or the item whose key
  // collided with ptr.
  //
  // @return true if there was no collision and the item was successfully
  // inserted.  false otherwise.
  //
  // Note: When using the r-value reference form of |insert_or_find|, the
  // pointer passed to the function is *only* consumed when there is no
  // collision and the item is successfully inserted into the collection (in
  // which case, the collection owns the passed pointer).  In the case that
  // there is a collision, the user's pointer is not consumed and is left as is.
  //
  bool
  insert_or_find (const ptr_type &ptr, iterator *iter = nullptr)
  {
    return insert_or_find (ptr_type (ptr), iter);
  }

  bool
  insert_or_find (
      // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
      ptr_type &&ptr, iterator *iter = nullptr)
  {
    raw_ptr_type obj = ptr_traits::get_raw (ptr);
    raw_ptr_type collision = nullptr;

    internal_insert (ptr, &collision);

    if (collision)
      {
        observer::record_insert_collision (obj, iterator (collision));
      }

    if (iter)
      {
        *iter = collision ? iterator (collision) : iterator (obj);
      }

    return !collision;
  }

  // insert_or_replace
  //
  // Find the element in the tree with the same key as *ptr and replace
  // it with ptr, then return the pointer to the element which was replaced.
  // If no element in the tree shares a key with *ptr, simply add ptr to
  // the tree and return nullptr.
  //
  ptr_type
  insert_or_replace (const ptr_type &ptr)
  {
    return insert_or_replace (ptr_type (ptr));
  }

  ptr_type
  insert_or_replace (ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    LX_DEBUG_ASSERT (!node_traits::node_state (*ptr).in_container ());

    raw_ptr_type collision = nullptr;
    internal_insert (ptr, &collision);

    // If there was a collision, swap our node with the node we collided
    // with.
    if (collision)
      {
        LX_DEBUG_ASSERT (ptr != nullptr);
        observer::record_insert_replace (iterator (collision),
                                         ptr_traits::get_raw (ptr));
        return internal_swap (collision, ktl::move (ptr));
      }

    return nullptr;
  }

  // pop_front and pop_back
  //
  // Removes either the left-most or right-most member of tree and transfers
  // the pointer to the caller.  If the list is empty, return a nullptr
  // instance of ptr_type.
  ptr_type
  pop_front ()
  {
    return internal_erase (m_left_most);
  }
  ptr_type
  pop_back ()
  {
    return internal_erase (m_right_most);
  }

  // find
  //
  // Find the first node in the tree whose key matches "key" and return an
  // iterator to it.  Return end() if no node in the tree has a key which
  // matches "key".
  const_iterator
  find (const key_type &key) const
  {
    raw_ptr_type node = m_root;

    while (detail::valid_sentinel_ptr (node))
      {
        auto node_key = key_traits::get_key (*node);

        if (key_traits::equal_to (key, node_key))
          {
            return const_iterator (node);
          }

        auto &ns = node_traits::node_state (*node);
        node = key_traits::less_than (key, node_key) ? ns.m_left : ns.m_right;
      }

    return end ();
  }

  iterator
  find (const key_type &key)
  {
    const_iterator citer
        = const_cast<const container_type *> (this)->find (key);
    return iterator (citer.m_node);
  }

  // upper_bound
  //
  // Find the first node in the tree whose key is strictly greater than the
  // caller provided key.  Returns end() if no such node exists.
  const_iterator
  upper_bound (const key_type &key) const
  {
    return internal_upper_lower_bound<upper_bound_traits> (key);
  }

  iterator
  upper_bound (const key_type &key)
  {
    const_iterator citer
        = const_cast<const container_type *> (this)->upper_bound (key);
    return iterator (citer.m_node);
  }

  // lower_bound
  //
  // Find the first node in the tree whose key is greater than or equal to the
  // caller provided key.  Returns end() if no such node exists.
  const_iterator
  lower_bound (const key_type &key) const
  {
    return internal_upper_lower_bound<lower_bound_traits> (key);
  }

  iterator
  lower_bound (const key_type &key)
  {
    const_iterator citer
        = const_cast<const container_type *> (this)->lower_bound (key);
    return iterator (citer.m_node);
  }

  // erase
  //
  // Remove the first element in the tree whose key matches "key" and return a
  // pointer the removed object.  Return a nullptr instance of ptr_type if no
  // such element exists in the tree.
  ptr_type
  erase (const key_type &key)
  {
    return erase (find (key));
  }

  // erase (direct)
  //
  // Remove the object directly referenced either by "iter" or "obj" from the
  // tree and return a pointer to it.  In the case of an iterator based erase,
  // return a nullptr instance of ptr_type if the iterator is invalid.  It is
  // an error to either use a valid iterator from a different tree instance,
  // or to attempt to remove an element which is not currently a member of
  // this tree instance.
  ptr_type
  erase (const iterator &iter)
  {
    if (!iter.is_valid ())
      {
        return ptr_type (nullptr);
      }

    return internal_erase (&(*iter));
  }

  ptr_type
  erase (value_type &obj)
  {
    return internal_erase (&obj);
  }

  // clear
  //
  // Clear out the tree, unlinking all of the elements in the process.  For
  // managed pointer types, this will release all references held by the tree
  // to the objects which were in it.
  void
  clear ()
  {
    if (is_empty ())
      {
        return;
      }

    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_root));
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_left_most));
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_right_most));

    // Clear the left and right sentinels right now so that we don't have
    // to worry about special casing them while cleaning up the tree.
    node_traits::node_state (*m_left_most).m_left = nullptr;
    node_traits::node_state (*m_right_most).m_right = nullptr;

    raw_ptr_type owner = sentinel ();
    raw_ptr_type *link_ptr = &m_root;

    while (true)
      {
        auto &ns = node_traits::node_state (**link_ptr);

        if ((ns.m_left == nullptr) && (ns.m_right == nullptr))
          {
            // Leaf node.  Trim it.  Start by reclaiming the pointer
            // reference (if this is a managed pointer type) and holding
            // onto it until the end of this scope.  Note, we need to flag
            // this temp copy of the reference as UNUSED in case the pointer
            // type is unmanaged.
            LX_DEBUG_ASSERT (ns.m_parent == owner);
            ptr_type leaf = ptr_traits::reclaim (*link_ptr);

            // This leaf node node now has no parent, and the pointer which
            // pointed to us is now null.
            ns.m_parent = nullptr;
            *link_ptr = nullptr;

            // Now that the node has been removed from the tree, inform any observer
            // that the node has been cleared by calling record_erase, but do not
            // provide any "invalidated" node iterator which exists up-tree of the
            // node which was just removed.  The entire tree is being cleared, so
            // any augmented invariant the tree is maintaining is about to become
            // undefined anyway.
            observer::record_erase (ptr_traits::get_raw (leaf), iterator ());

            // If we are removing the root, and it is a leaf node, then we
            // are done.
            if (link_ptr == &m_root)
              {
                break;
              }

            // Now climb back up the tree.
            link_ptr = &get_link_ptr_to_node (owner);
            owner = node_traits::node_state (*owner).m_parent;
          }
        else
          {
            // Non-leaf node, descend.  We have already detached the left
            // and right sentinels, so we shouldn't be seeing any here.
            LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (ns.m_left));
            LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (ns.m_right));

            owner = *link_ptr;
            link_ptr = (ns.m_left != nullptr) ? &ns.m_left : &ns.m_right;
          }
      }

    LX_DEBUG_ASSERT (m_root == nullptr);
    m_left_most = sentinel ();
    m_right_most = sentinel ();
    m_size_tracker.reset ();
  }

  // clear_unsafe
  //
  // See comments in kbl/intrusive_single_list.h
  // Think carefully before calling this!
  void
  clear_unsafe ()
  {
    static_assert (
        ptr_traits::IS_MANAGED == false,
        "clear_unsafe is not allowed for containers of managed pointers");
    static_assert (node_traits::node_state_type::NODE_OPTIONS
                       & node_options::ALLOW_CLEAR_UNSAFE,
                   "Container does not support clear_unsafe.  Consider adding "
                   "node_options::ALLOW_CLEAR_UNSAFE to your node storage.");

    m_root = nullptr;
    m_left_most = sentinel ();
    m_right_most = sentinel ();
    m_size_tracker.reset ();
  }

  // swap : swaps the contents of two trees.
  void
  swap (wavl_tree &other)
  {
    ktl::swap (m_root, other.m_root);
    ktl::swap (m_left_most, other.m_left_most);
    ktl::swap (m_right_most, other.m_right_most);
    m_size_tracker.swap (other.m_size_tracker);

    // Fix up the sentinel values.
    fix_sentinels_after_swap ();
    other.fix_sentinels_after_swap ();
  }

  // size_slow
  //
  // count the elements in the list in O(n) fashion
  size_t
  size_slow () const
  {
    // It is illegal to call this if the user requested constant order size
    // operations.
    static_assert (LIST_SIZE_ORDER == size_order::N,
                   "size_slow is only allowed when using a list which has "
                   "O(N) size!  Use size() instead.");

    size_t size = 0;

    for (auto iter = cbegin (); iter != cend (); ++iter)
      {
        size++;
      }

    return size;
  }

  // size : Only allowed when the user has selected an size_order::CONSTANT for this list.
  size_t
  size () const
  {
    static_assert (LIST_SIZE_ORDER == size_order::CONSTANT,
                   "size is only allowed when using a list which has O(1) "
                   "size!  Use size_slow() instead.");
    return m_size_tracker.count ();
  }

  // erase_if
  //
  // Find the first member of the list which satisfies the predicate given by
  // 'fn' and erase it from the list, returning a referenced pointer to the
  // removed element.  Return nullptr if no element satisfies the predicate.
  template <typename UnaryFn>
  ptr_type
  erase_if (UnaryFn fn)
  {
    for (auto iter = begin (); iter != end (); ++iter)
      {
        if (fn (*iter))
          {
            return erase (iter);
          }
      }
    return ptr_type (nullptr);
  }

  // find_if
  //
  // Find the first member of the list which satisfies the predicate given by
  // 'fn' and return a const& to the ptr_type in the list which refers to it.
  // Return nullptr if no member satisfies the predicate.
  template <typename UnaryFn>
  const_iterator
  find_if (UnaryFn fn) const
  {
    for (auto iter = begin (); iter != end (); ++iter)
      {
        if (fn (*iter))
          {
            return const_iterator (iter.m_node);
          }
      }

    return const_iterator (sentinel ());
  }

  template <typename UnaryFn>
  iterator
  find_if (UnaryFn fn)
  {
    const_iterator citer
        = const_cast<const container_type *> (this)->find_if (fn);
    return iterator (citer.m_node);
  }

private:
  friend class tests::intrusive_containers::wavl_tree_checker;
  friend class tests::intrusive_containers::wavl_balance_test_observer;

  // The traits of a non-const iterator
  struct iterator_traits
  {
    using ref_type = typename ptr_traits::ref_type;
    using raw_ptr_type = typename ptr_traits::raw_ptr_type;
  };

  // The traits of a const iterator
  struct const_iterator_traits
  {
    using ref_type = typename ptr_traits::const_ref_type;
    using raw_ptr_type = typename ptr_traits::const_raw_ptr_type;
  };

  // Trait classes used to help implement symmetric operations.
  //
  // Notes about notation:
  // + LR denotes Left for the Forward version of the operation and Right
  //   for the Reverse version.
  // + RL denotes Right for the Forward version of the operation and Left
  //   for the Reverse version.
  //
  // Examples...
  // Forward : LR-child of node x == the left child of node x.
  // Reverse : LR-child of node x == the right child of node x.
  //
  // Forward : RL-most node of the tree == the right most node of the tree
  // Reverse : RL-most node of the tree == the left most node of the tree
  struct reverse_traits; // fwd decl
  struct forward_traits
  {
    using inverse = reverse_traits;

    template <typename node_state>
    static raw_ptr_type &
    lr_child (node_state &ns)
    {
      return ns.m_left;
    }
    template <typename node_state>
    static raw_ptr_type &
    rl_child (node_state &ns)
    {
      return ns.m_right;
    }

    static raw_ptr_type &
    lr_most (container_type &tree)
    {
      return tree.m_left_most;
    }
    static raw_ptr_type &
    rl_most (container_type &tree)
    {
      return tree.m_right_most;
    }
  };

  struct reverse_traits
  {
    using inverse = forward_traits;

    template <typename node_state>
    static raw_ptr_type &
    lr_child (node_state &ns)
    {
      return ns.m_right;
    }
    template <typename node_state>
    static raw_ptr_type &
    rl_child (node_state &ns)
    {
      return ns.m_left;
    }

    static raw_ptr_type &
    lr_most (container_type &tree)
    {
      return tree.m_right_most;
    }
    static raw_ptr_type &
    rl_most (container_type &tree)
    {
      return tree.m_left_most;
    }
  };

  // Trait classes used to define the bound condition for upper_bound and
  // lower_bound.
  struct upper_bound_traits
  {
    static bool
    go_right (const key_type &key, const key_type &node_key)
    {
      return key_traits::equal_to (node_key, key)
             || key_traits::less_than (node_key, key);
    }
  };

  struct lower_bound_traits
  {
    static bool
    go_right (const key_type &key, const key_type &node_key)
    {
      return key_traits::less_than (node_key, key);
    }
  };

  // The shared implementation of the iterator
  template <class IterTraits> class iterator_impl
  {
  public:
    using value_type = typename container_type::value_type;
    using reference = typename IterTraits::ref_type;
    using pointer = typename IterTraits::raw_ptr_type;
    using difference_type = ptrdiff_t;
    using iterator_category = ktl::bidirectional_iterator_tag;

    iterator_impl () {}
    iterator_impl (const iterator_impl &other) { m_node = other.m_node; }

    iterator_impl &
    operator= (const iterator_impl &other)
    {
      m_node = other.m_node;
      return *this;
    }

    bool
    is_valid () const
    {
      return detail::valid_sentinel_ptr (m_node);
    }
    explicit
    operator bool () const
    {
      return is_valid ();
    }
    bool
    operator== (const iterator_impl &other) const
    {
      return m_node == other.m_node;
    }
    bool
    operator!= (const iterator_impl &other) const
    {
      return m_node != other.m_node;
    }

    // Prefix
    iterator_impl &
    operator++ ()
    {
      if (is_valid ())
        {
          advance<forward_traits> ();
        }
      return *this;
    }

    iterator_impl &
    operator-- ()
    {
      // If this was a default constructed iterator, then it cannot
      // back up.
      if (m_node != nullptr)
        {
          // If we are at the end() of the tree, then recover the tree
          // pointer from the sentinel and back up to the right-most node.
          if (detail::is_sentinel_ptr (m_node))
            {
              m_node = detail::unmake_sentinel<container_type *> (m_node)
                           ->m_right_most;
            }
          else
            {
              advance<reverse_traits> ();
            }
        }

      return *this;
    }

    // Postfix
    iterator_impl
    operator++ (int)
    {
      iterator_impl ret (*this);
      ++(*this);
      return ret;
    }

    iterator_impl
    operator-- (int)
    {
      iterator_impl ret (*this);
      --(*this);
      return ret;
    }

    iterator_impl
    parent () const
    {
      LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_node));
      auto &ns = node_traits::node_state (*m_node);
      return iterator_impl (ns.m_parent);
    }

    iterator_impl
    left () const
    {
      LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_node));
      auto &ns = node_traits::node_state (*m_node);
      return iterator_impl (ns.m_left);
    }

    iterator_impl
    right () const
    {
      LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_node));
      auto &ns = node_traits::node_state (*m_node);
      return iterator_impl (ns.m_right);
    }

    typename ptr_traits::ptr_type
    copy_pointer () const
    {
      return is_valid () ? ptr_traits::copy (m_node) : nullptr;
    }

    typename IterTraits::ref_type
    operator* () const
    {
      LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_node));
      return *m_node;
    }
    typename IterTraits::raw_ptr_type
    operator->() const
    {
      LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_node));
      return m_node;
    }

  private:
    friend container_type;

    iterator_impl (typename ptr_traits::raw_ptr_type node) : m_node (node) {}

    template <typename lr_traits>
    void
    advance ()
    {
      LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_node));

      // Find the next node in the ordered sequence.
      // key.  This will be either...
      // 1) The RL-most child of our LR-hand sub-tree.
      // 2) Our first ancestor for which we are a LR-hand descendant.
      auto ns = &node_traits::node_state (*m_node);
      auto rl_child = lr_traits::rl_child (*ns);
      if (rl_child != nullptr)
        {
          m_node = rl_child;

          // The RL-hand child of the RL-most node is terminated
          // using the sentinel value for this tree instead of nullptr.
          // Have we hit it?  If so, then we are done.
          if (detail::is_sentinel_ptr (m_node))
            {
              return;
            }

          // While we can go LR, do so.
          auto lr_child
              = lr_traits::lr_child (node_traits::node_state (*m_node));
          while (lr_child != nullptr)
            {
              LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (lr_child));
              m_node = lr_child;
              lr_child
                  = lr_traits::lr_child (node_traits::node_state (*m_node));
            }

          return;
        }

      // Climb up the tree until we traverse a LR-hand link.  Because
      // of the sentinel termination, we should never attempt to climb
      // up past the root.
      bool done;
      ns = &node_traits::node_state (*m_node);
      do
        {
          LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (ns->m_parent));

          auto parent_ns = &node_traits::node_state (*ns->m_parent);
          done = (lr_traits::lr_child (*parent_ns) == m_node);

          LX_DEBUG_ASSERT (done
                           || (lr_traits::rl_child (*parent_ns) == m_node));

          m_node = ns->m_parent;
          ns = parent_ns;
        }
      while (!done);
    }

    typename ptr_traits::raw_ptr_type m_node = nullptr;
  }; // class iterator_impl

  // move semantics only
  wavl_tree (const wavl_tree &) = delete;
  wavl_tree &operator= (const wavl_tree &) = delete;

  void
  internal_insert (ptr_type &ptr, raw_ptr_type *collision = nullptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);

    auto &ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (ns.is_valid () && !ns.in_container ());

    // The rank of an inserted node always starts at 0.
    ns.m_rank = {};

    // If the tree is currently empty, then this is easy.
    if (m_root == nullptr)
      {
        ns.m_parent = sentinel ();
        ns.m_left = sentinel ();
        ns.m_right = sentinel ();

        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (m_left_most)
                         && detail::is_sentinel_ptr (m_right_most));
        m_left_most = ptr_traits::get_raw (ptr);
        m_right_most = ptr_traits::get_raw (ptr);

        m_root = ptr_traits::leak (ptr);
        m_size_tracker.inc (1);
        observer::record_insert (root ());
        return;
      }

    // Find the proper position for this node.
    auto key = key_traits::get_key (*ptr);
    bool is_left_most = true;
    bool is_right_most = true;
    raw_ptr_type parent = m_root;
    raw_ptr_type *owner;

    while (true)
      {
        auto parent_key = key_traits::get_key (*parent);

        // Looks like we collided with an object in the collection which has
        // the same key as the object being inserted.  This is only allowed
        // during an insert_or_find operation (collision is non-null).
        // Assert this in debug builds.  If this is an insert_or_find
        // operation, fill out the collision [out] parameter so the called
        // knows which object he/she collided with.  Either way, do not
        // actually insert the object.
        if (key_traits::equal_to (key, parent_key))
          {
            LX_DEBUG_ASSERT (collision && *collision == nullptr);
            *collision = parent;
            return;
          }

        // Update user-defined invariants in the subtree node only when the
        // key does not collide.
        observer::record_insert_traverse (ptr_traits::get_raw (ptr),
                                          iterator (parent));

        auto &parent_ns = node_traits::node_state (*parent);

        // Decide which side of the current parent-under-consideration the
        // node to be inserted belongs on.  If we are going left, then we
        // are no longer right-most, and vice-versa.
        if (key_traits::less_than (key, parent_key))
          {
            owner = &parent_ns.m_left;
            is_right_most = false;
          }
        else
          {
            owner = &parent_ns.m_right;
            is_left_most = false;
          }

        // If we would have run out of valid pointers in the direction we
        // should be searching, then we are done.
        if (!detail::valid_sentinel_ptr (*owner))
          {
            break;
          }

        // We belong on a side of the parent-under-consideration which
        // already has a child.  Move down to the child and consider it
        // instead.
        parent = *owner;
      }

    // We know that we are not the root of the tree, therefore we cannot be
    // both left and right-most.
    LX_DEBUG_ASSERT (!is_left_most || !is_right_most);

    if (is_right_most)
      {
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (*owner));
        ns.m_right = sentinel ();
        m_right_most = ptr_traits::get_raw (ptr);
      }
    else if (is_left_most)
      {
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (*owner));
        ns.m_left = sentinel ();
        m_left_most = ptr_traits::get_raw (ptr);
      }

    // The owner link must either be nullptr or the sentinel.  This is
    // equivalent to saying that the pointer is not valid (using the pointer
    // traits definition of "valid").
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (*owner) == false);
    ns.m_parent = parent;

    *owner = ptr_traits::leak (ptr);
    m_size_tracker.inc (1);

    observer::record_insert (iterator (*owner));

    // Finally, perform post-insert balance operations.
    balance_post_insert (*owner);
  }

  ptr_type
  internal_erase (raw_ptr_type ptr)
  {
    if (!detail::valid_sentinel_ptr (ptr))
      {
        return ptr_type (nullptr);
      }

    auto &ns = node_traits::node_state (*ptr);
    raw_ptr_type *owner = &get_link_ptr_to_node (ptr);
    LX_DEBUG_ASSERT (*owner == ptr);

    // If the node we want to remove has two children, swap it with the
    // left-most node of the right-hand sub-tree before proceeding.  This
    // will guarantee that we are operating in a 0 or 1 child case.
    if (detail::valid_sentinel_ptr (ns.m_left)
        && detail::valid_sentinel_ptr (ns.m_right))
      {
        raw_ptr_type *new_owner = &ns.m_right;
        auto new_ns = &node_traits::node_state (*ns.m_right);

        while (new_ns->m_left != nullptr)
          {
            LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (new_ns->m_left));
            new_owner = &new_ns->m_left;
            new_ns = &node_traits::node_state (*new_ns->m_left);
          }

        owner = swap_with_right_descendant (*owner, *new_owner);
        LX_DEBUG_ASSERT (*owner == ptr);
      }

    // Now that we know our relationship with our parent, go ahead and start
    // the process of removing the node.  Keep track of the target node's
    // parent, whether it was it's parent's left or right child, and whether
    // it was a 1-child or a 2-child.  We will need this info when it comes
    // time to rebalance.
    raw_ptr_type parent = ns.m_parent;
    bool was_one_child;
    bool was_left_child;

    LX_DEBUG_ASSERT (parent != nullptr);
    if (!detail::is_sentinel_ptr (parent))
      {
        auto &parent_ns = node_traits::node_state (*parent);

        was_one_child = ns.rank_parity () != parent_ns.rank_parity ();
        was_left_child = &parent_ns.m_left == owner;
      }
    else
      {
        was_one_child = false;
        was_left_child = false;
      }

    // reclaim our refernce from our owner and unlink.  We return the to the
    // caller when we are done.
    ptr_type removed = ptr_traits::reclaim (*owner);
    *owner = nullptr;

    // We know that we have at most one child.  If we do have a child,
    // promote it to our position.  While we are handling the cases,
    // maintain the LR-most bookkeeping.  Consider the 1 and 0 child cases
    // separately.
    //
    // 1-child case:
    // We are promoting the LR-child.  If we were RL-most, then our RL-child
    // is the sentinel value.  We need to transfer this sentinel value to
    // the RL-most node in our LR-subtree.  We also need to update the
    // parent pointer of our LR-child to point to the removed node's parent.
    //
    // 0-child case:
    // We are not promoting any node, but we may or may not have been the
    // LR-most.
    //
    // ++ If the target is both the left and right-most node in the tree, it
    //    is a leaf, then the target *must* be the final node in the tree.  The
    //    tree's left and right-most need to be updated to be the sentinel
    //    value, and the sentinels need to be cleared from the target node's
    //    state structure.
    // ++ If the target is the LR-most node in the tree and a leaf, then its
    //    parent is now the LR-most node in the tree.  We need to transfer
    //    the sentinel from the target's LR-child to the pointer which used
    //    to point to it, and update the LR-most bookkeeping in the tree to
    //    point to the target's parent. The target node's RL-child should
    //    already be nullptr.
    // ++ If the target neither the left nor the right most node in the
    //    tree, then nothing special needs to happen with regard to the
    //    left/right-most bookkeeping.
    raw_ptr_type target = ptr_traits::get_raw (removed);
    if (detail::valid_sentinel_ptr (ns.m_left))
      {
        promote_lr_child<forward_traits> (*owner, target);
      }
    else if (detail::valid_sentinel_ptr (ns.m_right))
      {
        promote_lr_child<reverse_traits> (*owner, target);
      }
    else
      {
        // The target's LR-child is the sentinel if and only if the target
        // is the LR-most node in the tree.
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (ns.m_left)
                         == (m_left_most == target));
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (ns.m_right)
                         == (m_right_most == target));

        if (detail::is_sentinel_ptr (ns.m_left))
          {
            if (detail::is_sentinel_ptr (ns.m_right))
              {
                // Target is both left and right most.
                if constexpr (LIST_SIZE_ORDER == size_order::CONSTANT)
                  {
                    LX_DEBUG_ASSERT (m_size_tracker.count () == 1);
                  }
                LX_DEBUG_ASSERT (detail::is_sentinel_ptr (ns.m_parent));
                m_left_most = sentinel ();
                m_right_most = sentinel ();
                ns.m_left = nullptr;
                ns.m_right = nullptr;
              }
            else
              {
                // Target is just left most.
                LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (ns.m_parent));
                LX_DEBUG_ASSERT (ns.m_right == nullptr);
                m_left_most = ns.m_parent;
                *owner = ns.m_left;
                ns.m_left = nullptr;
              }
          }
        else if (detail::is_sentinel_ptr (ns.m_right))
          {
            // Target is just right most.
            LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (ns.m_parent));
            LX_DEBUG_ASSERT (ns.m_left == nullptr);
            m_right_most = ns.m_parent;
            *owner = ns.m_right;
            ns.m_right = nullptr;
          }

        // Disconnect the target's parent pointer and we should be done.
        ns.m_parent = nullptr;
      }

    // At this point in time, the target node should have been completely
    // removed from the tree.  Its internal state should be valid, and
    // indicate that it is not in the container.
    LX_DEBUG_ASSERT (ns.is_valid () && !ns.in_container ());

    // Update the count bookkeeping.
    m_size_tracker.dec (1);
    observer::record_erase (target, iterator (parent));

    // Time to rebalance.  We know that we don't need to rebalance if we
    // just removed the root (IOW - its parent was the sentinel value).
    if (!detail::is_sentinel_ptr (parent))
      {
        if (was_one_child)
          {
            // If the node we removed was a 1-child, then we may have just
            // turned its parent into a 2,2 leaf node.  If so, we have a
            // leaf node with non-zero rank and need to fix the problem.
            balance_post_erase_fix22_leaf (parent);
          }
        else
          {
            // If the node we removed was a 2-child, the we may have just
            // created a 3 child which we need to fix.  The balance routine
            // will handle checking for us, but it will need to know whether
            // the node we removed was its parent's left or right child in
            // order to un-ambiguously perform the check.
            if (was_left_child)
              {
                balance_post_erase_fix_lr3_child<forward_traits> (parent);
              }
            else
              {
                balance_post_erase_fix_lr3_child<reverse_traits> (parent);
              }
          }
      }

    // Give the reference to the node we just removed back to the caller.
    return removed;
  }

  // Swap a node which is currently in the tree with a new node.
  //
  // old_node *must* already be in the tree.
  // new_node *must* not be in the tree.
  // old_node and new_node *must* have the same key.
  //
  ptr_type
  internal_swap (
      raw_ptr_type old_node,
      ptr_type &&
          new_node) // NOLINT(cppcoreguidelines-rvalue-reference-param-not-moved)
  {
    LX_DEBUG_ASSERT (old_node != nullptr);
    LX_DEBUG_ASSERT (new_node != nullptr);
    LX_DEBUG_ASSERT (key_traits::equal_to (key_traits::get_key (*old_node),
                                           key_traits::get_key (*new_node)));

    auto &old_ns = node_traits::node_state (*old_node);
    auto &new_ns = node_traits::node_state (*new_node);
    auto new_raw = ptr_traits::get_raw (new_node);

    LX_DEBUG_ASSERT (old_ns.in_container ());
    LX_DEBUG_ASSERT (!new_ns.in_container ());

    // Start with the left child state.
    if (detail::valid_sentinel_ptr (old_ns.m_left))
      {
        // Fix the left-child's parent pointer.
        node_traits::node_state (*old_ns.m_left).m_parent = new_raw;
      }
    else
      {
        // We have no left child, so there is no left-child parent pointer
        // to fixup, but we may need to fix the left-most bookkeeping.
        if (detail::is_sentinel_ptr (old_ns.m_left))
          {
            LX_DEBUG_ASSERT (m_left_most == old_node);
            m_left_most = new_raw;
          }
      }
    new_ns.m_left = old_ns.m_left;
    old_ns.m_left = nullptr;

    // Same routine, but this time with the right child state.
    if (detail::valid_sentinel_ptr (old_ns.m_right))
      {
        // Fix the right-child's parent pointer.
        node_traits::node_state (*old_ns.m_right).m_parent = new_raw;
      }
    else
      {
        // We have no right child, so there is no right-child parent pointer
        // to fixup, but we may need to fix the right-most bookkeeping.
        if (detail::is_sentinel_ptr (old_ns.m_right))
          {
            LX_DEBUG_ASSERT (m_right_most == old_node);
            m_right_most = new_raw;
          }
      }
    new_ns.m_right = old_ns.m_right;
    old_ns.m_right = nullptr;

    // Don't forget transfer the rank bookkeeping from the old node to the
    // new node.
    new_ns.m_rank = old_ns.m_rank;

    // Finally, update the pointer which pointed to the old node to point to
    // the new node, taking ownership of the managed reference (if any) in
    // the process.  The update the parent pointers, and finally reclaim the
    // reference from the node we just swapped out and give it back to the
    // caller.
    get_link_ptr_to_node (old_node) = ptr_traits::leak (new_node);
    new_ns.m_parent = old_ns.m_parent;
    old_ns.m_parent = nullptr;
    return ptr_traits::reclaim (old_node);
  }

  template <typename BoundTraits>
  const_iterator
  internal_upper_lower_bound (const key_type &key) const
  {
    raw_ptr_type node = m_root;
    raw_ptr_type found = sentinel ();

    while (detail::valid_sentinel_ptr (node))
      {
        auto node_key = key_traits::get_key (*node);

        if (BoundTraits::go_right (key, node_key))
          {
            // If we need to look for a larger node value (key > node_key in
            // the case of lower_bound, key >= node_key in the case of
            // upper_bound), then go right.  If we cannot go right, then
            // there is other element in this container whose key satisfies
            // the bound condition.  Break out of the loop and return the
            // best node we have found so far.
            auto &ns = node_traits::node_state (*node);

            if (ns.m_right == nullptr)
              {
                break;
              }

            node = ns.m_right;
          }
        else
          {
            // If this node's key must be greater than or equal to the
            // user's key.  This node is now our candidate for our found
            // node.
            found = node;

            // If this node has a left-hand child, it is possible that there
            // is a better bound somewhere underneath it.  Set the node
            // pointer to the root of the left hand sub-tree and keep
            // looking.
            node = node_traits::node_state (*node).m_left;
          }
      }

    return const_iterator (found);
  }

  raw_ptr_type
  sentinel () const noexcept
  {
    return detail::make_sentinel<raw_ptr_type> (this);
  }

  // Swaps the positions of two nodes, one of which is guaranteed to be a
  // right-hand descendant of the other.
  //
  // @note Node #1 is the ancestor node while node #2 is the descendant node.
  //
  // @param  ptr_ref1 A reference to the pointer which points to node #1.
  // @param  ptr_ref2 A reference to the pointer which points to node #2.
  // @return The new pointer to the pointer which points to node #1.
  //
  raw_ptr_type *
  swap_with_right_descendant (raw_ptr_type &ptr_ref1, raw_ptr_type &ptr_ref2)
  {
    raw_ptr_type node1 = ptr_ref1;
    raw_ptr_type node2 = ptr_ref2;

    auto &ns1 = node_traits::node_state (*node1);
    auto &ns2 = node_traits::node_state (*node2);

    auto ns1_lp = detail::valid_sentinel_ptr (ns1.m_left)
                      ? &node_traits::node_state (*ns1.m_left).m_parent
                      : nullptr;
    auto ns2_lp = detail::valid_sentinel_ptr (ns2.m_left)
                      ? &node_traits::node_state (*ns2.m_left).m_parent
                      : nullptr;
    auto ns2_rp = detail::valid_sentinel_ptr (ns2.m_right)
                      ? &node_traits::node_state (*ns2.m_right).m_parent
                      : nullptr;

    // node 2 is a right-hand descendant of node 1, so node 1's right hand
    // pointer must be valid.
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (ns1.m_right));
    auto ns1_rp = &node_traits::node_state (*ns1.m_right).m_parent;

    // Start by updating the LR-most bookkeeping.  Node 1 cannot be the
    // right-most node, and node 2 cannot be the left most node (because we
    // know that node 2 is to the right of node 1).
    //
    // If node 1 is currently the left-most, then node 2 will be when we are
    // done.  Likewise, if node 2 is currently the right-most, then node 1
    // will be the right-most when we are done.
    if (node1 == m_left_most)
      {
        m_left_most = node2;
      }
    if (node2 == m_right_most)
      {
        m_right_most = node1;
      }

    // next, swap the core state of node 1 and node 2.
    ktl::swap (ns1.m_parent, ns2.m_parent);
    ktl::swap (ns1.m_left, ns2.m_left);
    ktl::swap (ns1.m_right, ns2.m_right);
    ktl::swap (ns1.m_rank, ns2.m_rank);

    // At this point, there are two scenarios.
    //
    // Case #1
    // Node 2 was an indirect descendant of node 1.  In this case, all we
    // need to do is swap the ptr_ref[12] pointers and fix-up the various
    // children's parent pointers (when they exist).
    //
    // Case #2
    // Node 2 was the direct descendant of node 1; in this case the right
    // hand child.  In this case, we know 2 things...
    //
    // 1) node1.right is the same pointer as ptr_ref2
    // 2) node2.parent is the same pointer as node 1's right-child's parent.
    //
    // Because of this (and because of the swapping of core state prior to
    // this), we know...
    //
    // 1) node1.parent currently points to node 1, but should point to node 2.
    // 2) node2.right currently points to node 2, but should point to node 1.
    // 3) ptr_ref1 still points to node 1, but should point to node 2.
    // 4) node2.parent (aka; ns1_rp) currently points to node 1's old
    //    parent (which is correct).
    //
    // We fix issues 1-3 by swapping ptr_ref1 and node2.right, and by
    // directly setting setting node1.parent to node2.
    //
    // Finally, we need to return the new pointer to the pointer which
    // points to node 1.  In case #1, this is just ptr_ref2.  In case #2,
    // however, this has become node 2's right hand pointer.
    //
    // Perform the common child fixup first, then deal with the special
    // cases.
    if (ns1_lp)
      {
        *ns1_lp = node2;
      }
    if (ns2_lp)
      {
        *ns2_lp = node1;
      }
    if (ns2_rp)
      {
        *ns2_rp = node1;
      }

    if (&ptr_ref2 != &ns1.m_right)
      {
        // Case #1.
        ktl::swap (ptr_ref1, ptr_ref2);
        *ns1_rp = node2;
        return &ptr_ref2;
      }
    else
      {
        LX_DEBUG_ASSERT (ns1.m_parent == node1);
        LX_DEBUG_ASSERT (ns2.m_right == node2);
        ktl::swap (ptr_ref1, ns2.m_right);
        ns1.m_parent = node2;
        return &ns2.m_right;
      }
  }

  // Promote the LR-child of a node to be removed into the node's position.
  // Update the LR-node bookkeeping in the process.  The lr_traits will
  // determine if we are promoting the left or right child (the forward
  // operation promotes left).
  //
  // Requirements:
  // ++ The node being removed *must* have an LR-child.
  // ++ The node being removed *must not* have an RL-child.
  // ++ The owner reference *must* have already been disconnected from the
  //    node to be removed.
  //
  // @param owner A reference to the pointer which points to the node to be
  // removed.
  // @param node A pointer to the node to be removed.
  //
  template <typename lr_traits>
  void
  promote_lr_child (raw_ptr_type &owner, raw_ptr_type node)
  {
    LX_DEBUG_ASSERT (owner == nullptr);
    LX_DEBUG_ASSERT (node != nullptr);

    auto &ns = node_traits::node_state (*node);
    raw_ptr_type &lr_child = lr_traits::lr_child (ns);
    raw_ptr_type &rl_child = lr_traits::rl_child (ns);

    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (lr_child)
                     && !detail::valid_sentinel_ptr (rl_child));

    // Promote by transferring the LR-Child pointer to the owner pointer and
    // fixing up the LR-Child's parent pointer be the current parent of the
    // node to be removed.
    owner = lr_child;   // owner now points to the promoted node.
    lr_child = nullptr; // the node being removed no longer has any lr child.
    node_traits::node_state (*owner).m_parent = ns.m_parent;

    // The removed node is the RL-most node if (and only if) its RL-child
    // was the sentinel value.
    raw_ptr_type &rl_most = lr_traits::rl_most (*this);
    LX_DEBUG_ASSERT ((rl_most == node) == detail::is_sentinel_ptr (rl_child));
    if (detail::is_sentinel_ptr (rl_child))
      {
        // The target node was the RL-most.  Find the new RL-most node. It will
        // be the RL-most node in the LR-subtree of the target node.  Once
        // found, update the RL-child of the new RL-most node to be the
        // sentinel value.
        raw_ptr_type replacement = owner;
        raw_ptr_type *next_rl_child;

        while (true)
          {
            auto &replacement_ns = node_traits::node_state (*replacement);
            next_rl_child = &lr_traits::rl_child (replacement_ns);

            LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (*next_rl_child));
            if (*next_rl_child == nullptr)
              {
                break;
              }

            replacement = *next_rl_child;
          }

        // Update the bookkeeping.
        rl_most = replacement;
        *next_rl_child = sentinel ();
        rl_child = nullptr;
      }

    // Unlink the parent pointer for the target node and we should be done.
    // The left and right children of the target node should already be
    // nullptr by now.
    ns.m_parent = nullptr;
    LX_DEBUG_ASSERT (ns.m_left == nullptr);
    LX_DEBUG_ASSERT (ns.m_right == nullptr);
  }

  // After we have swapped contents with another tree, we need to fix up the
  // sentinel values so that they refer to the proper tree.  Otherwise tree
  // A's sentinels will point at tree B's, and vice-versa.
  void
  fix_sentinels_after_swap ()
  {
    if (m_root)
      {
        LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (m_root));
        LX_DEBUG_ASSERT (m_left_most
                         && !detail::is_sentinel_ptr (m_left_most));
        LX_DEBUG_ASSERT (m_right_most
                         && !detail::is_sentinel_ptr (m_right_most));

        auto &root_ns = node_traits::node_state (*m_root);
        auto &left_most_ns = node_traits::node_state (*m_left_most);
        auto &right_most_ns = node_traits::node_state (*m_right_most);

        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (left_most_ns.m_left));
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (right_most_ns.m_right));

        root_ns.m_parent = sentinel ();
        left_most_ns.m_left = sentinel ();
        right_most_ns.m_right = sentinel ();
      }
    else
      {
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (m_left_most));
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (m_right_most));
        m_left_most = sentinel ();
        m_right_most = sentinel ();
      }
  }

  // get_link_ptr_to_node.
  //
  // Obtain a reference to the pointer which points to node.  The will either be
  // a reference to the node's parent's left child, right child, or the root
  // node of the tree if the child has no parent.
  raw_ptr_type &
  get_link_ptr_to_node (raw_ptr_type node)
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (node));

    auto &ns = node_traits::node_state (*node);
    if (detail::is_sentinel_ptr (ns.m_parent))
      {
        LX_DEBUG_ASSERT (ns.m_parent == sentinel ());
        LX_DEBUG_ASSERT (m_root == node);
        return m_root;
      }

    LX_DEBUG_ASSERT (ns.m_parent != nullptr);
    auto &parent_ns = node_traits::node_state (*ns.m_parent);
    if (parent_ns.m_left == node)
      {
        return parent_ns.m_left;
      }

    LX_DEBUG_ASSERT (parent_ns.m_right == node);
    return parent_ns.m_right;
  }

  // rotate_lr<lr_traits>
  //
  // Perform a rotate-LR operation at 'node'.
  //
  // Let...
  // x = node
  // y = LR-Child of x (if any)
  // z = x's parent.
  //
  // A rotate-LR operation at 'node' is defined as follows.
  // 1) z becomes the LR-Child of x
  // 2) y becomes the RL-Child of z
  // 3) x takes z's position in the tree
  //
  // If [XYZ]_link is the pointer which points to [XYZ], then we can describe
  // the operation as the following permutation of the links.
  //
  //   link  | before | swap1 | swap2 |
  // --------+--------+-------+-------+
  //  x_link |   x    |   y   |   y   +
  //  y_link |   y    |   x   |   z   +
  //  z_link |   z    |   z   |   x   +
  //
  // Note that link's are bi-directional.  We need to update the parent
  // pointers as well.  Let g be z's parent at the start of the operation.
  // The permutation should be.
  //
  //   node  | P(n) before | P(n) after |
  // --------+-------------+------------+
  //    x    |      z      |     g      |
  //    y    |      x      |     z      |
  //    z    |      g      |     x      |
  //
  // We should not need to worry about the LR-most-ness of any of the nodes.
  // Reasoning is as follows...
  //
  // 1) z might be the LR-most node in the tree, but only if it has no
  //    LR-Child.  It cannot be the RL-most node in the tree, because we know
  //    that it has an RL-child (x).  When we rotate, z moves to the LR.  So
  //    if it or one of its LR-children was LR-most, they remain that way.
  // 2) x might be the RL-most node in the tree, but only if it has no
  //    RL-child.  It cannot be the LR-most node in the tree because it is the
  //    RL-child of z.  When we rotate, x moves up in the tree following z's
  //    RL-child link.  This means that if x was on the RL-edge of the tree
  //    (implying that it or one of its children was RL-most), it remains
  //    there, preserving the RL-most-ness of it or its children.
  // 3) Before the rotation, y cannot be either the RL-most node in the tree
  //    (it is x's LR-child), or the LR-most node in the tree (it's parent, x,
  //    is z's RL-child).  After the rotation, y still cannot be either
  //    LR-most (it is now z's RL-child) or RL-most (it's parent, z, is x's
  //    LR-child).
  template <typename lr_traits>
  void
  rotate_lr (raw_ptr_type node, raw_ptr_type parent)
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (node)); // Node must be valid
    LX_DEBUG_ASSERT (
        detail::valid_sentinel_ptr (parent)); // Node must have a parent

    // Aliases, just to make the code below match the notation used above.
    raw_ptr_type x = node;
    raw_ptr_type z = parent;

    auto &x_ns = node_traits::node_state (*x);
    auto &z_ns = node_traits::node_state (*z);

    // x must be the RL-child of z.
    LX_DEBUG_ASSERT (lr_traits::rl_child (z_ns) == x);

    raw_ptr_type &x_link = lr_traits::rl_child (z_ns);
    raw_ptr_type &y_link = lr_traits::lr_child (x_ns);
    raw_ptr_type &z_link = get_link_ptr_to_node (z);

    raw_ptr_type g = z_ns.m_parent;
    raw_ptr_type y = y_link;

    // The pointer to y cannot be a sentinel, because that would imply that
    // x was LR-most.
    LX_DEBUG_ASSERT (!detail::is_sentinel_ptr (y));

    // Record the rotation observation before the links are updated. The children are specified here
    // as a left rotation. These are transformed by the lr_traits for the right rotation case.
    observer::record_rotation (
        iterator (x), iterator (y), iterator (lr_traits::rl_child (x_ns)),
        iterator (z), iterator (lr_traits::lr_child (z_ns)));

    // Permute the downstream links.
    raw_ptr_type tmp = x_link;
    x_link = y_link;
    y_link = z_link;
    z_link = tmp;

    // Update the parent pointers (note that y may not exist).
    x_ns.m_parent = g;
    z_ns.m_parent = x;
    if (y)
      {
        node_traits::node_state (*y).m_parent = z;
      }
  }

  // post_insert_fixup_lr<lr_traits>
  //
  // Called after the promotion stage of an insert operation, when node's
  // parent has become 0,2 node and the rank rule needs to be restored.
  //
  // If node is the LR-child of parent, define...
  // x = node
  // y = RL-child of x
  // z = parent
  //
  // There are two possibilities of what to do next.
  //
  // if (y is null) or (y is a 2-child)
  // then...
  // 1) rotate-RL about x
  // 2) demote z
  //
  // OR
  //
  // if (y is a 1-child)
  // then...
  // 1) rotate-LR about y
  // 2) rotate-RL about y
  // 3) promote y
  // 4) demote x
  // 5) demote z
  template <typename lr_traits>
  void
  post_insert_fixup_lr (raw_ptr_type node, raw_ptr_type parent)
  {
    using rl_traits = typename lr_traits::inverse;

    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (node));
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (parent));

    auto &node_ns = node_traits::node_state (*node);
    auto &parent_ns = node_traits::node_state (*parent);

    LX_DEBUG_ASSERT (lr_traits::lr_child (parent_ns) == node);

    raw_ptr_type rl_child = lr_traits::rl_child (node_ns);
    auto rl_child_ns = detail::valid_sentinel_ptr (rl_child)
                           ? &node_traits::node_state (*rl_child)
                           : nullptr;
    if (!rl_child_ns
        || (rl_child_ns->rank_parity () == node_ns.rank_parity ()))
      {
        // Case #1; single rotation
        //
        // Start by performing a rotate-RL at node
        rotate_lr<rl_traits> (node, parent);
        observer::record_insert_rotation ();

        // Now demote node's old parent (now its LR-child)
        parent_ns.demote_rank ();
      }
    else
      {
        // Case #2; double rotation.
        //
        // Start by performing a rotate-LR at rl_child.  Afterwards,
        // rl_child will be LR-child of parent (and node is now its
        // LR-child).  rotate-RL at rl_child.
        rotate_lr<lr_traits> (rl_child, node);
        rotate_lr<rl_traits> (rl_child, parent);
        observer::record_insert_double_rotation ();

        // 1 promotion and 2 demotions.
        rl_child_ns->promote_rank ();
        node_ns.demote_rank ();
        parent_ns.demote_rank ();
      }
  }

  // balance_post_insert
  //
  // Execute the bottom-up post-insert rebalancing algorithm.
  //
  // @param node A pointer to the node which was just inserted.
  //
  void
  balance_post_insert (raw_ptr_type node)
  {
    // We do not balance the tree after inserting the first (root)
    // node, so we should be able to assert that we have a valid parent.
    auto node_ns = &node_traits::node_state (*node);
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (node_ns->m_parent));

    // If we have a sibling, then our parent just went from being a 1,2
    // unary node into a 1,1 binary node and no action needs to be taken.
    raw_ptr_type parent = node_ns->m_parent;
    auto parent_ns = &node_traits::node_state (*parent);
    if (detail::valid_sentinel_ptr (parent_ns->m_left)
        && detail::valid_sentinel_ptr (parent_ns->m_right))
      {
        return;
      }

    // We have no sibling, therefor we just changed our parent from a 1,1
    // leaf node into a 0,1 unary node.  The WAVL rank rule states that all
    // rank differences are 1 or 2; 0 is not allowed.  Rebalance the tree in
    // order to restore the rule.
    //
    // Start with the promotions.  Pseudo code is...
    //
    // while (is_valid(parent) && parent is a 0,1 node)
    //    promote parent
    //    climb up the tree
    bool node_parity;
    bool parent_parity;
    bool sibling_parity;
    bool is_left_child;
    do
      {
        // Promote
        parent_ns->promote_rank ();
        observer::record_insert_promote ();

        // Climb
        node = parent;
        node_ns = &node_traits::node_state (*node);
        parent = node_ns->m_parent;

        // If we have run out of room to climb, then we must be done.
        if (!detail::valid_sentinel_ptr (parent))
          {
            return;
          }

        // We have a parent.  Determine the relationship between our rank
        // parity,  our parent's rank parity, and our sibling's rank parity
        // (if any).  Note; null children have a rank of -1, therefor the
        // rank parity of a sibling is always odd (1).  In the process, make
        // a note of whether we are our parent's left or right child.
        parent_ns = &node_traits::node_state (*parent);
        is_left_child = (parent_ns->m_left == node);
        if (is_left_child)
          {
            sibling_parity
                = detail::valid_sentinel_ptr (parent_ns->m_right)
                      ? node_traits::node_state (*parent_ns->m_right)
                            .rank_parity ()
                      : true;
          }
        else
          {
            LX_DEBUG_ASSERT (parent_ns->m_right == node);
            sibling_parity = detail::valid_sentinel_ptr (parent_ns->m_left)
                                 ? node_traits::node_state (*parent_ns->m_left)
                                       .rank_parity ()
                                 : true;
          }

        node_parity = node_ns->rank_parity ();
        parent_parity = parent_ns->rank_parity ();

        // We need to keep promoting and climbing if we just turned our new
        // parent into a 0,1 node.  Let N, P and S denote the current node,
        // parent, and sibling parities.  Working out the truth tables, our
        // parent is now a 0,1 node iff (!N * !P * S) + (N * P * !S)
      }
    while ((!node_parity && !parent_parity && sibling_parity)
           || (node_parity && parent_parity && !sibling_parity));

    // OK.  At this point, we know that we have a parent, and our parent is
    // not a 0,1 node.  Either our rank rule has been restored and we are
    // done, or our parent is 0,2 and we need to perform either one or two
    // rotations.  Start by checking to see if our parent is 0,2.  Using the
    // notation from above...
    //
    // ++ our parent is a 0,2 node iff (!N * !P * !S) + (N * P * S).
    // ++ which implies that we are finished iff (N != P) + (N != S)
    //
    if ((node_parity != parent_parity) || (node_parity != sibling_parity))
      {
        return;
      }

    // Looks like our parent is a 0,2 node.  Perform the post-insert fixup
    // operations, forward if we are our parent's left child, reverse if we
    // are our parent's right child.
    if (is_left_child)
      {
        post_insert_fixup_lr<forward_traits> (node, parent);
      }
    else
      {
        post_insert_fixup_lr<reverse_traits> (node, parent);
      }
  }

  // balance_post_erase_fix22_leaf
  //
  // Called after an erase operation which erased the 1-child of a node.
  // Checks to see if the node has become a 2,2 leaf node and takes
  // appropriate action to restore the rank rule if needed.
  void
  balance_post_erase_fix22_leaf (raw_ptr_type node)
  {
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (node));

    // If we just turned node into a 2,2 leaf, it will have no children and
    // odd rank-parity.  If it has even parity, or any children at all,
    // there is nothing we need to do.
    auto &ns = node_traits::node_state (*node);
    if (!ns.rank_parity () || detail::valid_sentinel_ptr (ns.m_left)
        || detail::valid_sentinel_ptr (ns.m_right))
      {
        return;
      }

    // Demote the node turning it into a 1,1 leaf.
    ns.demote_rank ();
    observer::record_erase_demote ();

    // By demoting this node, we may have just created a 3-child.  Find its
    // parent, figure out if it was the left or right child, then use the
    // balance_post_erase_fix_lr3_child method to check for the 3-child case
    // and deal with it if we need to.  If this node had no parent, then we
    // know that we are finished.
    LX_DEBUG_ASSERT (ns.m_parent != nullptr);
    if (detail::is_sentinel_ptr (ns.m_parent))
      {
        return;
      }

    auto &parent_ns = node_traits::node_state (*ns.m_parent);
    bool is_left_child = parent_ns.m_left == node;
    LX_DEBUG_ASSERT (is_left_child || (parent_ns.m_right == node));

    if (is_left_child)
      {
        balance_post_erase_fix_lr3_child<forward_traits> (ns.m_parent);
      }
    else
      {
        balance_post_erase_fix_lr3_child<reverse_traits> (ns.m_parent);
      }
  }

  // balance_post_erase_fix_lr3_child<lr_traits>
  //
  // Called during post-erase rebalancing when it is possible that a 3-child
  // may have been created.  There are 3 ways that this may have happened.
  //
  // 1) A node's 2-child leaf node was erased making the link to null a
  //    3-child link.
  // 2) A node's 2-child unary node was erased making the promoted node
  //    a 3-child.
  // 3) During rebalancing fix-up of a 2,2 leaf, the 2,2 leaf node is a
  //    2-child.  Demoting it to turn it into a 1,1 leaf makes it a 3-child.
  //
  // Note: this method is templated using lr_traits because the method needs to
  // know which link may have become a 3-child based on prior circumstances.
  // Without this knowledge, it is not possible to detect a 3 child using only
  // rank parity.  For this method, the LR-Child of 'node' is known to now be
  // either a 2-child or a 3-child, it cannot be a 1-child.
  template <typename lr_traits>
  void
  balance_post_erase_fix_lr3_child (raw_ptr_type node)
  {
    using rl_traits = typename lr_traits::inverse;
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (node));

    // Throughout this method, we will use the following notation.
    //
    // Let...
    // z = The node with the (potential) 3-child.
    // x = The (potential) 3-child.
    // y = x's sibling. (if any)
    //
    raw_ptr_type z = node;
    auto z_ns = &node_traits::node_state (*z);
    raw_ptr_type x = lr_traits::lr_child (*z_ns);

    // Check to see if x is a 3-child of z.  We know it is if...
    // 1) x exists and z has odd rank parity
    // 2) x does not exist and z has even rank parity
    if (detail::valid_sentinel_ptr (x) != z_ns->rank_parity ())
      {
        return;
      }

    // Phase 1, demotions.
    //
    // While x is a 3-child and y is a 2-child, or a 2,2 node
    //    Demote y if it is is a 2,2 node
    //    Demote z
    //    Climb (set z = z-parent, update definitions of x and y)
    //
    bool x_is_lr_child = true;
    raw_ptr_type y = lr_traits::rl_child (*z_ns);
    while (true)
      {
        // We know that x is a 3 child, Determine the status of y.  We know
        // that whenever x is a 3-child that y must exist because...
        //
        // 1) z's rank is at least 2. In the case that x does not exist, x's rank
        //    is -1 so z's rank is (-1 + 3) = 2.  If x does exist, z's rank
        //    is even larger.
        // 2) The rank rule for the y,z relationship should currently hold,
        //    meaning that the rank difference between y and z is either 1 or 2,
        //    therefor y's rank is at least 0.
        // 3) Because y has non-negative rank, it must exist.
        LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (y));

        auto &y_ns = node_traits::node_state (*y);
        bool y_is_2_child = (y_ns.rank_parity () == z_ns->rank_parity ());

        // Our next steps are already determined and don't involve y if
        // y is currently a 2 child.  Don't bother to compute
        // y_is_22_node if we already know that y is a 2-child.
        if (!y_is_2_child)
          {
            bool y_is_22_node;
            if (y_ns.rank_parity ())
              {
                // If y has odd rank parity, it is a 2,2 node if both its
                // children have odd parity, meaning each child either does
                // not exist, or exists and has odd parity..
                y_is_22_node = ((!detail::valid_sentinel_ptr (y_ns.m_left)
                                 || node_traits::node_state (*y_ns.m_left)
                                        .rank_parity ())
                                && (!detail::valid_sentinel_ptr (y_ns.m_right)
                                    || node_traits::node_state (*y_ns.m_right)
                                           .rank_parity ()));
              }
            else
              {
                // If y has even rank parity, it can only be a 2,2 node if it is
                // a binary node and both of its children have even parity.
                y_is_22_node
                    = detail::valid_sentinel_ptr (y_ns.m_left)
                      && detail::valid_sentinel_ptr (y_ns.m_right)
                      && !node_traits::node_state (*y_ns.m_left).rank_parity ()
                      && !node_traits::node_state (*y_ns.m_right)
                              .rank_parity ();
              }

            // If y is neither a 2-child or a 2,2 node, then we are done
            // with phase 1.  x is still a 3-child, but it will take one or
            // more rotations to fix the problem.
            if (!y_is_22_node)
              {
                break;
              }
          }

        // Demote z.  If y was a 1-child, demote y as well.
        z_ns->demote_rank ();
        observer::record_erase_demote ();

        if (!y_is_2_child)
          {
            y_ns.demote_rank ();
            observer::record_erase_demote ();
          }

        // Climb.  If we cannot climb because we have no parent, or we can
        // climb and the new x is no longer a 3-child, then we are done
        // with the rebalance operation.
        if (!detail::valid_sentinel_ptr (z_ns->m_parent))
          {
            return;
          }

        bool x_rank_parity = z_ns->rank_parity ();
        x = z;
        z = z_ns->m_parent;
        z_ns = &node_traits::node_state (*z);
        if (z_ns->rank_parity () == x_rank_parity)
          {
            return;
          }

        x_is_lr_child = (lr_traits::lr_child (*z_ns) == x);
        y = x_is_lr_child ? lr_traits::rl_child (*z_ns)
                          : lr_traits::lr_child (*z_ns);
      }

    // Phase 2, rotations
    //
    // At this point, we know...
    //
    // 1) z exists
    // 2) x is a 3-child of z (but may not exist).
    // 3) y exists (because x is a 3-child of z, see above)
    // 4) y is not a 2-child of z (so, z is a 1,3 node)
    // 5) y is not a 2,2 node.
    //
    // We will need to perform either 1 or 2 rotations to fix this problem.
    // Which directions we rotate will now depend on whether or not x is a
    // left or right child of z.  Invoke the post-erase rotation method
    // using the traits which will normalize the notation so that x is an
    // LR-child of z.
    if (x_is_lr_child)
      {
        balance_post_erase_do_rotations<lr_traits> (y, z);
      }
    else
      {
        balance_post_erase_do_rotations<rl_traits> (y, z);
      }
  }

  // balance_post_erase_do_rotations<lr_traits>
  //
  // Refer to the notes at the end of balance_post_erase_fix_lr3_child<lr_traits>
  // for a description of the current situation.  In addition to the
  // assertions there, we also now know that x is the LR-Child of z (and
  // therefor y is the RL-child of z) (note; x is only indirectly involved
  // here, so not passed as an argument).
  template <typename lr_traits>
  void
  balance_post_erase_do_rotations (raw_ptr_type y, raw_ptr_type z)
  {
    using rl_traits = typename lr_traits::inverse;
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (y));
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (z));

    auto &y_ns = node_traits::node_state (*y);
    auto &z_ns = node_traits::node_state (*z);

    // Let...
    // v = the LR-child of y
    // w = the RL-child of y
    //
    // Perform rotations to fix the fact that x is a 3-child of z.  We will
    // need to do 1 of 2 things depending on whether w is a 1-child or
    // 2-child of y.
    //
    raw_ptr_type w = lr_traits::rl_child (y_ns);
    bool w_rank_parity = detail::valid_sentinel_ptr (w)
                             ? node_traits::node_state (*w).rank_parity ()
                             : true;
    if (y_ns.rank_parity () != w_rank_parity)
      {
        // Case #1: w is a 1-child of y
        //
        // 1)  rotate-LR at y
        // 2)  Promote y
        // 3a) If z is a leaf, demote it twice.
        // 3b) else demote z once.
        rotate_lr<lr_traits> (y, z);
        observer::record_erase_rotation ();

        y_ns.promote_rank ();

        if (!detail::valid_sentinel_ptr (z_ns.m_left)
            && !detail::valid_sentinel_ptr (z_ns.m_right))
          {
            z_ns.double_demote_rank ();
          }
        else
          {
            z_ns.demote_rank ();
          }
      }
    else
      {
        // Case #2: w is a 2-child of y
        //
        // 1) rotate-RL at v
        // 2) rotate-LR at v
        // 3) Promote v twice.
        // 3) Demote y once.
        // 3) Demote z twice.
        raw_ptr_type v = lr_traits::lr_child (y_ns);
        LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (v)); // v must exist
        auto &v_ns = node_traits::node_state (*v);
        LX_DEBUG_ASSERT (v_ns.rank_parity ()
                         != y_ns.rank_parity ()); // v must be a 1-child of y

        // TODO(johngro) : Special case the implementation of a double
        // rotation operation.  It would almost certainly be more efficient
        // than performing 2 sequential single rotation operations.
        rotate_lr<rl_traits> (v, y);
        rotate_lr<lr_traits> (v, z);
        observer::record_erase_double_rotation ();

        v_ns.double_promote_rank ();
        y_ns.demote_rank ();
        z_ns.double_demote_rank ();
      }
  }

  // Tree state consists of...
  //
  // 1) a root node
  // 2) a left-most node
  // 3) a right-most node
  // 4) a count of nodes
  //
  // Technically, only #1 is required.  #2-4 are optimizations to assist in
  // iteration and size operations.
  raw_ptr_type m_root = nullptr;
  raw_ptr_type m_left_most = sentinel ();
  raw_ptr_type m_right_most = sentinel ();
  [[no_unique_address]] detail::size_tracker<list_size_order_param>
      m_size_tracker;
};

// tagged_wavl_tree<> is intended for use with containable_base_classes<>.
//
// For an easy way to allow instances of your class to live in multiple
// intrusive containers at once, simply derive from
// containable_base_classes<YourContainables<ptr_type, tag_type>...> and then
// use this template instead of wavl_tree<> as the container, passing the same
// tag type you used earlier as the third parameter.
//
// See comments on containable_base_classes<> in
// kbl/intrusive_container_utils.h for more details.
//
template <
    typename key_type, typename ptr_type, typename tag_type,
    typename key_traits = default_keyed_object_traits<
        key_type, typename detail::container_ptr_traits<ptr_type>::value_type>,
    size_order LIST_SIZE_ORDER = size_order::CONSTANT,
    typename observer
    = tests::intrusive_containers::default_wavl_tree_observer>
using tagged_wavl_tree
    = wavl_tree<key_type, ptr_type, key_traits, tag_type, LIST_SIZE_ORDER,
                default_wavl_tree_traits<ptr_type, tag_type>, observer>;

template <typename ptr_type, typename tag_type,
          node_options Options = node_options::NONE>
using tagged_wavl_tree_containable
    = wavl_tree_containable<ptr_type, Options, tag_type>;

} // namespace kbl

#endif // KBL_INTRUSIVE_WAVL_TREE_H
