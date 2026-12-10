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
// Intrusive doubly-linked list (ring + sentinel pointer representation).
// Adapted from Zircon's fbl/intrusive_double_list.h.

#ifndef KBL_INTRUSIVE_DOUBLE_LIST_H
#define KBL_INTRUSIVE_DOUBLE_LIST_H

#include <kbl/intrusive_container_node_utils.h>
#include <kbl/intrusive_container_utils.h>
#include <kbl/intrusive_pointer_traits.h>
#include <ktl/iterator.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace kbl
{

// ---- Usage and implementation notes ----
//
// doubly_linked_list follows the intrusive membership and pointer-ownership
// patterns of singly_linked_list, including managed pointers.  See the usage
// notes and examples in <kbl/intrusive_single_list.h> for object lifetimes,
// default/custom traits, and membership in multiple containers.
//
// In addition to the singly-linked interface, it provides:
//   * O(1) push_back, pop_back, and back, as well as their front equivalents.
//   * insert before an element, in addition to insert_after.
//   * O(1) erase by iterator or object reference, in addition to erase_next.
//   * Bidirectional iteration, including stepping from end () to the tail.
//
// The container holds one raw head pointer, set to its sentinel when empty.
// Members have raw m_prev and m_next links.  Next links and the head pointer
// collectively retain the managed references transferred into the list; prev
// links never acquire extra references.  The head's prev link points to the
// tail, so back access is O(1).  The tail's next link is the list-specific
// sentinel, which allows reverse iterators to recover the owning list.

namespace detail
{
template <typename PtrType> class doubly_linked_list_base;
} // namespace detail

// The two links needed for an object's membership.  Node traits expose one
// instance per membership; unlinked nodes have both links set to null.
template <typename PtrType, node_options Options = node_options::NONE>
struct doubly_linked_list_node_state
    : public detail::common_node_state_base<
          doubly_linked_list_node_state<PtrType, Options>>
{
private:
  using base = detail::common_node_state_base<
      doubly_linked_list_node_state<PtrType, Options>>;

public:
  using ptr_type = PtrType;
  using ptr_traits = detail::container_ptr_traits<ptr_type>;
  static constexpr node_options NODE_OPTIONS = Options;

  constexpr doubly_linked_list_node_state () noexcept {}

  ~doubly_linked_list_node_state ()
  {
    LX_DEBUG_ASSERT (is_valid ());
    if constexpr (!(NODE_OPTIONS & node_options::ALLOW_CLEAR_UNSAFE))
      {
        LX_DEBUG_ASSERT (!in_container ());
      }
  }

  [[nodiscard]] bool
  is_valid () const noexcept
  {
    return (m_next == nullptr) == (m_prev == nullptr);
  }

  [[nodiscard]] bool
  in_container () const noexcept
  {
    return m_next != nullptr;
  }

  template <typename NodeTraits>
  ptr_type
  remove_from_container ()
  {
    static_assert (NODE_OPTIONS & node_options::ALLOW_REMOVE_FROM_CONTAINER,
                   "Node does not support direct remove_from_container()");
    return detail::doubly_linked_list_base<ptr_type>::template internal_erase<
        NodeTraits> (*this);
  }

  // Delegate the node_options copy/move checks to common_node_state_base.
  // These operations never copy or assign the node's own membership links.
  doubly_linked_list_node_state (const doubly_linked_list_node_state &other)
      : base (other)
  {
  }

  doubly_linked_list_node_state &
  operator= (const doubly_linked_list_node_state &other)
  {
    this->base::operator= (other);
    return *this;
  }

  doubly_linked_list_node_state (
      doubly_linked_list_node_state &&other) noexcept
      : base (ktl::move (other))
  {
  }

  doubly_linked_list_node_state &
  operator= (doubly_linked_list_node_state &&other) noexcept
  {
    this->base::operator= (ktl::move (other));
    return *this;
  }

private:
  template <typename, typename, size_order, typename>
  friend class doubly_linked_list;
  template <typename> friend class detail::doubly_linked_list_base;

  typename ptr_traits::raw_ptr_type m_next = nullptr;
  typename ptr_traits::raw_ptr_type m_prev = nullptr;
};

template <typename PtrType, node_options Options, typename TagType>
struct doubly_linked_listable;

// Select the object's default node, or its tagged node supplied through
// containable_base_classes.  Custom traits provide a compatible node_state
// accessor instead.  The mix-in below supplies the necessary friendship.
template <typename PtrType, typename TagType>
struct default_doubly_linked_list_traits
{
private:
  using value_type =
      typename detail::container_ptr_traits<PtrType>::value_type;

public:
  using ptr_type = PtrType;
  using tag_type = TagType;
  using ptr_traits = detail::container_ptr_traits<ptr_type>;

  static auto &
  node_state (typename ptr_traits::ref_type obj) noexcept
  {
    if constexpr (ktl::is_same_v<tag_type, default_object_tag>)
      {
        return obj.m_dll_node_state;
      }
    else
      {
        return obj.template get_containable_by_tag<tag_type> ()
            .m_dll_node_state;
      }
  }

  using node_state_type
      = ktl::decay_t<ktl::invoke_result_t<decltype (node_state),
                                          typename ptr_traits::ref_type>>;
};

// Mix-in supplying node state for the default traits.  Direct node removal
// requires ALLOW_REMOVE_FROM_CONTAINER and an unsized destination list.
template <typename PtrType, node_options Options = node_options::NONE,
          typename TagType = default_object_tag>
struct doubly_linked_listable
{
public:
  using ptr_type = PtrType;
  using tag_type = TagType;
  static constexpr node_options NODE_OPTIONS = Options;

  [[nodiscard]] bool
  in_container () const noexcept
  {
    using node = doubly_linked_listable<ptr_type, Options, tag_type>;
    return node::m_dll_node_state.in_container ();
  }

  ptr_type
  remove_from_container ()
  {
    using list_traits = default_doubly_linked_list_traits<ptr_type, tag_type>;
    return m_dll_node_state.template remove_from_container<list_traits> ();
  }

private:
  friend struct default_doubly_linked_list_traits<ptr_type, tag_type>;
  doubly_linked_list_node_state<ptr_type, Options> m_dll_node_state;
};

namespace detail
{

template <typename PtrType> class doubly_linked_list_base
{
public:
  doubly_linked_list_base () noexcept : m_head (sentinel ()) {}
  ~doubly_linked_list_base () = default;

  using ptr_type = PtrType;
  using ptr_traits = detail::container_ptr_traits<ptr_type>;
  using raw_ptr_type = typename ptr_traits::raw_ptr_type;

protected:
  template <typename, node_options>
  friend struct ::kbl::doubly_linked_list_node_state;

  template <typename NodeTraits, typename NodeStateType>
  static ptr_type
  internal_erase (NodeStateType &node_ns)
  {
    // Direct removal must receive a valid node that is currently linked.
    LX_DEBUG_ASSERT (node_ns.is_valid () && node_ns.in_container ());

    // For a singleton, the predecessor is the node being removed itself.
    auto &prev_node_ns = NodeTraits::node_state (*node_ns.m_prev);

    // Removing the tail changes the head's prev link; otherwise change the
    // next node's prev link.  The tail sentinel identifies the owning head.
    auto &tgt_prev
        = detail::is_sentinel_ptr (node_ns.m_next)
              ? NodeTraits::node_state (*head_from_sentinel (node_ns.m_next))
                    .m_prev
              : NodeTraits::node_state (*node_ns.m_next).m_prev;

    // If the predecessor's next link is a sentinel, we are removing the head
    // and must update the container's head pointer.  Otherwise update the
    // predecessor's next link.  This also handles the singleton case.
    auto &tgt_next = detail::is_sentinel_ptr (prev_node_ns.m_next)
                         ? head_from_sentinel (prev_node_ns.m_next)
                         : prev_node_ns.m_next;

    raw_ptr_type erased = tgt_next;

    tgt_prev = node_ns.m_prev;
    tgt_next = node_ns.m_next;
    node_ns.m_prev = nullptr;
    node_ns.m_next = nullptr;

    return ptr_traits::reclaim (erased);
  }

  raw_ptr_type
  sentinel () const noexcept
  {
    return detail::make_sentinel<raw_ptr_type> (this);
  }

  // Empty lists store their sentinel here, allowing end () iterators to find
  // the container even when there is no element to supply a reverse link.
  raw_ptr_type m_head;

private:
  // Recover a reference to the head member of the list encoded by a sentinel.
  static raw_ptr_type &
  head_from_sentinel (raw_ptr_type node) noexcept
  {
    return detail::unmake_sentinel<doubly_linked_list_base<ptr_type> *> (node)
        ->m_head;
  }
};

} // namespace detail

template <typename PtrType, typename TagType = default_object_tag,
          size_order ListSizeOrder = size_order::N,
          typename NodeTraits
          = default_doubly_linked_list_traits<PtrType, TagType>>
class doubly_linked_list : public detail::doubly_linked_list_base<PtrType>
{
private:
  using base = detail::doubly_linked_list_base<PtrType>;

  // Private declarations for the mutable/const iterator implementation.
  template <typename IterTraits> class iterator_impl;
  struct iterator_traits;
  struct const_iterator_traits;

public:
  // Expose pointer, node, and container traits to callers and checkers.
  static constexpr size_order LIST_SIZE_ORDER = ListSizeOrder;
  using typename base::ptr_type;
  using tag_type = TagType;
  using node_traits = NodeTraits;

  using typename base::ptr_traits;
  using typename base::raw_ptr_type;
  using value_type = typename ptr_traits::value_type;
  using ref_type = typename ptr_traits::ref_type;
  using container_type
      = doubly_linked_list<PtrType, TagType, ListSizeOrder, NodeTraits>;

  // Standard bidirectional iterator types.
  using iterator = iterator_impl<iterator_traits>;
  using const_iterator = iterator_impl<const_iterator_traits>;

  // Both iterator-based and object-reference erase take constant time.
  static constexpr bool SUPPORTS_CONSTANT_ORDER_ERASE = true;
  static constexpr bool SUPPORTS_CONSTANT_ORDER_SIZE
      = (ListSizeOrder == size_order::CONSTANT);
  static constexpr bool IS_ASSOCIATIVE = false;
  static constexpr bool IS_SEQUENCED = true;

  // Construct an empty list.  Pointer ownership must agree with the node's
  // pointer type.  Direct removal is restricted to unsized lists because it
  // bypasses the container's size counter.
  doubly_linked_list () noexcept
  {
    using node_state = detail::node_state_t<node_traits, ref_type>;

    static_assert (
        ktl::is_same_v<ptr_type, typename node_state::ptr_type>,
        "doubly_linked_list pointer type must match its node pointer type");
    static_assert ((ListSizeOrder == size_order::N)
                       || !(node_state::NODE_OPTIONS
                            & node_options::ALLOW_REMOVE_FROM_CONTAINER),
                   "Nodes with ALLOW_REMOVE_FROM_CONTAINER cannot be used in "
                   "sized_doubly_linked_list");
  }

  // Transfer all memberships, including those of unmanaged-pointer lists.
  // Default-constructor delegation retains the compile-time node checks.
  doubly_linked_list (doubly_linked_list &&other_list) noexcept
      : doubly_linked_list ()
  {
    swap (other_list);
  }

  // Release any managed destination references, then take the source contents.
  // An unmanaged destination must already be empty.
  doubly_linked_list &
  operator= (doubly_linked_list &&other_list)
  {
    LX_DEBUG_ASSERT (ptr_traits::IS_MANAGED || is_empty ());
    clear ();
    swap (other_list);
    return *this;
  }

  // Managed lists release their references automatically.  Destroying a
  // nonempty unmanaged list is an error, diagnosed by LX_DEBUG_ASSERT.
  ~doubly_linked_list ()
  {
    if constexpr (!ptr_traits::IS_MANAGED)
      {
        LX_DEBUG_ASSERT (is_empty ());
        if constexpr (SUPPORTS_CONSTANT_ORDER_SIZE)
          {
            LX_DEBUG_ASSERT (m_size_tracker.count () == 0);
          }
      }
    else
      {
        clear ();
      }
  }

  // Standard begin/end and cbegin/cend accessors.
  [[nodiscard]] iterator
  begin () noexcept
  {
    return iterator (m_head);
  }

  [[nodiscard]] const_iterator
  begin () const noexcept
  {
    return const_iterator (m_head);
  }

  [[nodiscard]] const_iterator
  cbegin () const noexcept
  {
    return const_iterator (m_head);
  }

  [[nodiscard]] iterator
  end () noexcept
  {
    return iterator (sentinel ());
  }

  [[nodiscard]] const_iterator
  end () const noexcept
  {
    return const_iterator (sentinel ());
  }

  [[nodiscard]] const_iterator
  cend () const noexcept
  {
    return const_iterator (sentinel ());
  }

  // Construct an iterator from an object already linked into this list.
  [[nodiscard]] iterator
  make_iterator (value_type &obj) noexcept
  {
    LX_DEBUG_ASSERT (node_traits::node_state (obj).in_container ());
    return iterator (&obj);
  }

  [[nodiscard]] const_iterator
  make_iterator (const value_type &obj) const noexcept
  {
    LX_DEBUG_ASSERT (node_traits::node_state (const_cast<value_type &> (obj))
                         .in_container ());
    return const_iterator (&const_cast<value_type &> (obj));
  }

  // Construct an iterator without referring to the container.  Callers must
  // ensure safe access, including the node's lifetime and the required locks.
  // Static lock analysis cannot detect unguarded container access through an
  // independently materialized iterator.
  [[nodiscard]] static iterator
  materialize_iterator (value_type &obj) noexcept
  {
    LX_DEBUG_ASSERT (node_traits::node_state (obj).in_container ());
    return iterator (&obj);
  }

  [[nodiscard]] static const_iterator
  materialize_iterator (const value_type &obj) noexcept
  {
    LX_DEBUG_ASSERT (node_traits::node_state (const_cast<value_type &> (obj))
                         .in_container ());
    return const_iterator (&const_cast<value_type &> (obj));
  }

  // Return true when there are no elements, false otherwise.
  [[nodiscard]] bool
  is_empty () const noexcept
  {
    LX_DEBUG_ASSERT (m_head != nullptr);
    return detail::is_sentinel_ptr (m_head);
  }

  // Borrow the first object without unlinking it.  The list must be nonempty.
  [[nodiscard]] typename ptr_traits::ref_type
  front () noexcept
  {
    LX_DEBUG_ASSERT (!is_empty ());
    return *m_head;
  }

  [[nodiscard]] typename ptr_traits::const_ref_type
  front () const noexcept
  {
    LX_DEBUG_ASSERT (!is_empty ());
    return *m_head;
  }

  // Borrow the last object without unlinking it.  The list must be nonempty.
  [[nodiscard]] typename ptr_traits::ref_type
  back () noexcept
  {
    LX_DEBUG_ASSERT (!is_empty ());
    return *(node_traits::node_state (*m_head).m_prev);
  }

  [[nodiscard]] typename ptr_traits::const_ref_type
  back () const noexcept
  {
    LX_DEBUG_ASSERT (!is_empty ());
    return *(node_traits::node_state (*m_head).m_prev);
  }

  // Insert at the front.  ptr must be non-null and its node must be unlinked.
  // Lvalue/rvalue forms copy or transfer the managed reference, respectively.
  void
  push_front (const ptr_type &ptr)
  {
    push_front (ptr_type (ptr));
  }

  void
  push_front (ptr_type &&ptr)
  {
    internal_insert (m_head, ktl::move (ptr));
  }

  // Insert at the back, with the same pointer and membership requirements.
  void
  push_back (const ptr_type &ptr)
  {
    push_back (ptr_type (ptr));
  }

  void
  push_back (ptr_type &&ptr)
  {
    internal_insert (sentinel (), ktl::move (ptr));
  }

  // Insert before iter and return an iterator to the newly inserted object.
  // end () appends to the list; any element iterator must belong to this list.
  // ptr must be non-null and its corresponding node must not be linked.
  iterator
  insert (const iterator &iter, const ptr_type &ptr)
  {
    return insert (iter, ptr_type (ptr));
  }

  iterator
  insert (const iterator &iter, ptr_type &&ptr)
  {
    return internal_insert (iter.m_node, ktl::move (ptr));
  }

  // Object-reference form: before must already be a member of this list.
  iterator
  insert (value_type &before, const ptr_type &ptr)
  {
    return insert (before, ptr_type (ptr));
  }

  iterator
  insert (value_type &before, ptr_type &&ptr)
  {
    return internal_insert (&before, ktl::move (ptr));
  }

  // Transfer all of other_list before iter, leaving other_list empty.  iter
  // must belong to this list or equal its end (); the lists must be distinct.
  // The transfer changes links and counters without acquiring new references.
  void
  splice (const iterator &iter, doubly_linked_list &other_list)
  {
    raw_ptr_type before = iter.m_node;
    LX_DEBUG_ASSERT (before != nullptr);
    LX_DEBUG_ASSERT (m_head != nullptr);

    if (other_list.is_empty ())
      {
        return;
      }
    if (is_empty ())
      {
        LX_DEBUG_ASSERT (before == sentinel ());
        LX_DEBUG_ASSERT (before == m_head);
        swap (other_list);
        return;
      }

    // Inserting before the sentinel appends, so update the head's prev link.
    // Otherwise update the prev link of the element being inserted before.
    auto &prev_ns = node_traits::node_state (
        detail::is_sentinel_ptr (before) ? *m_head : *before);
    auto &tgt_prev = prev_ns.m_prev;

    // Inserting before the head changes m_head; all other positions change
    // the next link of the node that will precede the transferred list.
    auto &tgt_next = (m_head == before)
                         ? m_head
                         : (detail::is_sentinel_ptr (before)
                                ? node_traits::node_state (*tail ()).m_next
                                : node_traits::node_state (*tgt_prev).m_next);

    auto &other_head_ns = node_traits::node_state (*other_list.m_head);
    raw_ptr_type other_tail = other_list.tail ();
    auto &other_tail_ns = node_traits::node_state (*other_tail);

    // Join the transferred list's endpoints to their new neighbors.
    // First fix the two prev links, then the two next links.
    other_head_ns.m_prev = tgt_prev;
    tgt_prev = other_tail;

    other_tail_ns.m_next = tgt_next;
    tgt_next = other_list.m_head;

    // The source is now empty and must retain its own sentinel.
    other_list.m_head = other_list.sentinel ();

    // count () exists only for constant-size trackers.  Do not instantiate
    // it for size_order::N, whose tracker deliberately has no count accessor.
    if constexpr (ListSizeOrder == size_order::CONSTANT)
      {
        m_size_tracker.inc (other_list.m_size_tracker.count ());
        other_list.m_size_tracker.reset ();
      }
  }

  // Split immediately after iter and return the suffix in a new list.  iter
  // must identify a member of this list.  Using another list's member is
  // undefined behavior and may escape runtime detection.  Only unsized lists
  // support this O(1) operation; counting the suffix would require traversal.
  container_type
  split_after (const iterator &iter)
  {
    if (!iter.is_valid ())
      {
        // Diagnose an invalid split point; with debug assertions disabled,
        // leave the list unchanged and return an empty list.
        LX_DEBUG_ASSERT (false);
        return {};
      }
    return split_after (*iter.m_node);
  }

  // Object-reference form of split_after.  obj must likewise belong to this
  // list, not simply have a node linked into some other list.
  container_type
  split_after (value_type &obj)
  {
    static_assert (ListSizeOrder == size_order::N,
                   "split_after is not allowed for sized_doubly_linked_list");
    auto &a_ns = node_traits::node_state (obj);

    // An unlinked split point asserts, or yields an empty suffix when debug
    // assertions are disabled.  Splitting after the tail also yields empty.
    if (!a_ns.in_container ())
      {
        LX_DEBUG_ASSERT (false);
        return {};
      }

    if (detail::is_sentinel_ptr (a_ns.m_next))
      {
        // At the tail, the sentinel can verify that obj belongs to this list.
        LX_DEBUG_ASSERT (a_ns.m_next == sentinel ());
        return {};
      }

    // Let A be obj and B its successor.  Five pointers change:
    //   ret.m_head       -> B, the new suffix head;
    //   A.m_next         -> this->sentinel (), making A the retained tail;
    //   B.m_prev         -> the original tail, now ret's tail;
    //   this->head.prev  -> A;
    //   original tail's next -> ret.sentinel ().
    // This separates both forward boundaries and the two backward rings.
    container_type ret;
    auto &b_ns = node_traits::node_state (*a_ns.m_next);
    auto &head_ns = node_traits::node_state (*m_head);
    auto &tail_ns = node_traits::node_state (*head_ns.m_prev);

    ret.m_head = a_ns.m_next;
    a_ns.m_next = this->sentinel ();
    b_ns.m_prev = head_ns.m_prev;
    head_ns.m_prev = &obj;
    tail_ns.m_next = ret.sentinel ();

    return ret;
  }

  // Insert after iter and return the inserted element's iterator.  ptr must
  // be non-null and unlinked.  iter must name an element of this list, not a
  // default iterator or end ().
  iterator
  insert_after (const iterator &iter, const ptr_type &ptr)
  {
    return insert_after (iter, ptr_type (ptr));
  }

  iterator
  insert_after (const iterator &iter, ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (iter.is_valid ());
    auto &ns = node_traits::node_state (*iter.m_node);
    return internal_insert (ns.m_next, ktl::move (ptr));
  }

  // pop_front/pop_back remove an endpoint and transfer its pointer to the
  // caller.  Both return a null ptr_type for an empty list.
  ptr_type
  pop_front ()
  {
    return internal_erase (m_head);
  }

  ptr_type
  pop_back ()
  {
    return internal_erase (tail ());
  }

  // Unlink the specified object or iterator position and return its pointer.
  // An end () iterator yields null; an object or element iterator must belong
  // to this list, not another instance with the same container type.
  ptr_type
  erase (value_type &obj)
  {
    return internal_erase (&obj);
  }

  ptr_type
  erase (const iterator &iter)
  {
    return internal_erase (iter.m_node);
  }

  // Unlink the element following iter, returning null if iter names the tail.
  // iter must name a member of this list; default, end (), and foreign-list
  // iterators are not valid starting positions.
  ptr_type
  erase_next (const iterator &iter)
  {
    LX_DEBUG_ASSERT (iter.is_valid ());
    auto &ns = node_traits::node_state (*iter.m_node);

    if (detail::is_sentinel_ptr (ns.m_next))
      {
        LX_DEBUG_ASSERT (sentinel () == ns.m_next);
        return ptr_type (nullptr);
      }

    return internal_erase (ns.m_next);
  }

  // Unlink all elements and release any managed references held by the list.
  void
  clear ()
  {
    while (!is_empty ())
      {
        auto &head_ns = node_traits::node_state (*m_head);
        // Reclaim the owning pointer so it releases its reference at the end
        // of this iteration.  For raw pointers destruction does nothing, so
        // the temporary is marked maybe_unused.
        [[maybe_unused]] auto tmp = ptr_traits::reclaim (m_head);
        m_head = head_ns.m_next;
        head_ns.m_next = nullptr;
        head_ns.m_prev = nullptr;
      }

    // Reset the optional count after all nodes have been unlinked.
    m_size_tracker.reset ();
  }

  // Abandon all nodes without unlinking them.  See clear_unsafe's lifecycle
  // restrictions in <kbl/intrusive_single_list.h>; this is only for unmanaged
  // pointers with ALLOW_CLEAR_UNSAFE.  Think carefully before calling it.
  void
  clear_unsafe ()
  {
    static_assert (!ptr_traits::IS_MANAGED,
                   "clear_unsafe is not allowed for managed pointers");
    static_assert (node_traits::node_state_type::NODE_OPTIONS
                       & node_options::ALLOW_CLEAR_UNSAFE,
                   "Container does not support clear_unsafe; add "
                   "node_options::ALLOW_CLEAR_UNSAFE to node options");

    m_head = sentinel ();
    m_size_tracker.reset ();
  }

  // Exchange contents in O(1), repairing the container-specific tail markers.
  void
  swap (doubly_linked_list &other) noexcept
  {
    detail::swap_trivial (m_head, other.m_head);

    raw_ptr_type &sentinel_ptr
        = is_empty () ? m_head : node_traits::node_state (*tail ()).m_next;
    raw_ptr_type &other_sentinel_ptr
        = other.is_empty () ? other.m_head
                            : node_traits::node_state (*other.tail ()).m_next;

    sentinel_ptr = sentinel ();
    other_sentinel_ptr = other.sentinel ();
    m_size_tracker.swap (other.m_size_tracker);
  }

  // Count by traversal in O(n), only for size_order::N.  Constant-size lists
  // must use their maintained size () instead.
  [[nodiscard]] size_t
  size_slow () const noexcept
  {
    static_assert (
        ListSizeOrder == size_order::N,
        "size_slow() is only allowed for O(N) size lists; use size()");

    size_t count = 0;
    for (auto iter = cbegin (); iter != cend (); ++iter)
      {
        ++count;
      }
    return count;
  }

  // Return the maintained count in O(1), only for size_order::CONSTANT.
  [[nodiscard]] size_t
  size () const noexcept
  {
    static_assert (
        ListSizeOrder == size_order::CONSTANT,
        "size() is only allowed for O(1) size lists; use size_slow()");
    return m_size_tracker.count ();
  }

  // Remove the first object satisfying fn and return its pointer.  Return a
  // null ptr_type if no object matches; the predicate gets a const reference.
  template <typename UnaryFn>
  ptr_type
  erase_if (UnaryFn fn)
  {
    for (auto iter = begin (); iter != end (); ++iter)
      {
        if (fn (static_cast<typename ptr_traits::const_ref_type> (*iter)))
          {
            return erase (iter);
          }
      }
    return ptr_type (nullptr);
  }

  // Find the first object satisfying fn, returning its iterator or end ().
  template <typename UnaryFn>
  [[nodiscard]] const_iterator
  find_if (UnaryFn fn) const
  {
    for (auto iter = begin (); iter.is_valid (); ++iter)
      {
        if (fn (*iter))
          {
            return iter;
          }
      }
    return end ();
  }

  template <typename UnaryFn>
  [[nodiscard]] iterator
  find_if (UnaryFn fn)
  {
    const_iterator citer
        = const_cast<const container_type *> (this)->find_if (fn);
    return iterator (citer.m_node);
  }

  // Replace the first matching object with a copy of ptr and return the
  // removed pointer.  If no object matches, return null without consuming ptr.
  template <typename UnaryFn>
  ptr_type
  replace_if (UnaryFn fn, const ptr_type &ptr)
  {
    iterator iter = find_if (fn);
    if (!iter.is_valid ())
      {
        return nullptr;
      }
    return internal_swap (*iter, ptr_type (ptr));
  }

  // Move form: when no object matches, return the unused replacement pointer
  // instead of null, preserving ownership for the caller.
  template <typename UnaryFn>
  ptr_type
  replace_if (UnaryFn fn, ptr_type &&ptr)
  {
    iterator iter = find_if (fn);
    if (!iter.is_valid ())
      {
        return ktl::move (ptr);
      }
    return internal_swap (*iter, ktl::move (ptr));
  }

  // Replace a member in place and return the removed pointer.  target must
  // belong to this list; replacement must be non-null with an unlinked node.
  ptr_type
  replace (typename ptr_traits::ref_type target, ptr_type replacement)
  {
    return internal_swap (target, ktl::move (replacement));
  }

private:
  // Mutable and const traits share one bidirectional iterator implementation.
  struct iterator_traits
  {
    using ref_type = typename ptr_traits::ref_type;
    using raw_ptr_type = typename ptr_traits::raw_ptr_type;
  };

  struct const_iterator_traits
  {
    using ref_type = typename ptr_traits::const_ref_type;
    using raw_ptr_type = typename ptr_traits::const_raw_ptr_type;
  };

  template <class IterTraits> class iterator_impl
  {
  public:
    using value_type = typename ptr_traits::value_type;
    using reference = typename IterTraits::ref_type;
    using pointer = typename IterTraits::raw_ptr_type;
    using difference_type = ptrdiff_t;
    using iterator_category = ktl::bidirectional_iterator_tag;

    iterator_impl () noexcept = default;
    iterator_impl (const iterator_impl &other) noexcept = default;
    iterator_impl &operator= (const iterator_impl &other) noexcept = default;

    [[nodiscard]] bool
    is_valid () const noexcept
    {
      return !detail::is_sentinel_ptr (m_node) && (m_node != nullptr);
    }

    [[nodiscard]] bool
    operator== (const iterator_impl &other) const noexcept
    {
      return m_node == other.m_node;
    }

    iterator_impl &
    operator++ () noexcept
    {
      if (is_valid ())
        {
          auto &ns = node_traits::node_state (*m_node);
          m_node = ns.m_next;
          LX_DEBUG_ASSERT (m_node != nullptr);
        }
      return *this;
    }

    iterator_impl &
    operator-- () noexcept
    {
      if (m_node != nullptr)
        {
          if (detail::is_sentinel_ptr (m_node))
            {
              const list_type *list = unmake_sentinel (m_node);
              m_node = list->tail ();
            }
          else
            {
              auto &ns = node_traits::node_state (*m_node);
              m_node = ns.m_prev;
              LX_DEBUG_ASSERT (m_node != nullptr);

              // Walking backward from the head follows its prev link to the
              // tail.  Recognize the tail's sentinel next link and use end ()
              // instead of wrapping around to a visible tail element.
              auto &new_ns = node_traits::node_state (*m_node);
              if (detail::is_sentinel_ptr (new_ns.m_next))
                {
                  m_node = new_ns.m_next;
                }
            }
        }
      return *this;
    }

    iterator_impl
    operator++ (int) noexcept
    {
      iterator_impl ret (*this);
      ++(*this);
      return ret;
    }

    iterator_impl
    operator-- (int) noexcept
    {
      iterator_impl ret (*this);
      --(*this);
      return ret;
    }

    [[nodiscard]] typename ptr_traits::ptr_type
    copy_pointer () const
    {
      return is_valid () ? ptr_traits::copy (m_node) : nullptr;
    }

    [[nodiscard]] typename IterTraits::ref_type
    operator* () const noexcept
    {
      LX_DEBUG_ASSERT (is_valid ());
      return *m_node;
    }

    [[nodiscard]] typename IterTraits::raw_ptr_type
    operator->() const noexcept
    {
      LX_DEBUG_ASSERT (is_valid ());
      return m_node;
    }

  private:
    friend class doubly_linked_list<PtrType, TagType, ListSizeOrder,
                                    NodeTraits>;
    using list_type = const doubly_linked_list<PtrType, TagType, ListSizeOrder,
                                               NodeTraits>;

    explicit iterator_impl (typename ptr_traits::raw_ptr_type node) noexcept
        : m_node (node)
    {
    }

    static const list_type *
    unmake_sentinel (typename ptr_traits::raw_ptr_type p) noexcept
    {
      return static_cast<const list_type *> (
          detail::unmake_sentinel<typename list_type::base *> (p));
    }

    typename ptr_traits::raw_ptr_type m_node = nullptr;
  };

  // Container membership can be moved, but the container cannot be copied.
  doubly_linked_list (const doubly_linked_list &) = delete;
  doubly_linked_list &operator= (const doubly_linked_list &) = delete;

  // ptr_traits::leak transfers ownership into the list without a move call.
  iterator
  internal_insert (
      raw_ptr_type before,
      // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
      ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    LX_DEBUG_ASSERT (before != nullptr);
    LX_DEBUG_ASSERT (m_head != nullptr);

    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT ((ptr_ns.m_prev == nullptr) && (ptr_ns.m_next == nullptr));

    // Every successful insertion adds exactly one member.
    m_size_tracker.inc (1);

    // A singleton points backward to itself and forward to the sentinel.
    if (is_empty ())
      {
        LX_DEBUG_ASSERT (before == sentinel ());
        LX_DEBUG_ASSERT (before == m_head);

        raw_ptr_type new_item = ptr_traits::leak (ptr);
        ptr_ns.m_prev = new_item;
        ptr_ns.m_next = m_head;
        m_head = new_item;

        return make_iterator (*new_item);
      }

    // Appending updates the head's prev link; inserting before an element
    // updates that element's prev link.
    auto &prev_ns = node_traits::node_state (
        detail::is_sentinel_ptr (before) ? *m_head : *before);
    auto &tgt_prev = prev_ns.m_prev;

    // Prepending updates m_head.  Otherwise update the preceding node's next
    // link, using the tail when the insertion point is the sentinel.
    auto &tgt_next = (m_head == before)
                         ? m_head
                         : (detail::is_sentinel_ptr (before)
                                ? node_traits::node_state (*tail ()).m_next
                                : node_traits::node_state (*tgt_prev).m_next);

    // Initialize the new node's links before redirecting its neighbors.
    ptr_ns.m_next = tgt_next;
    ptr_ns.m_prev = tgt_prev;

    // Transfer the reference into the list and point both neighbors at it.
    raw_ptr_type new_item = ptr_traits::leak (ptr);
    tgt_next = new_item;
    tgt_prev = new_item;

    // The inserted node now has both its neighbors and its owned reference.
    return make_iterator (*new_item);
  }

  ptr_type
  internal_erase (raw_ptr_type node)
  {
    if (node == nullptr || detail::is_sentinel_ptr (node))
      {
        return ptr_type (nullptr);
      }

    // Account for removal, then let the base unlink the node.  Direct node
    // removal bypasses this counter and is therefore only allowed unsized.
    m_size_tracker.dec (1);
    return base::template internal_erase<node_traits> (
        node_traits::node_state (*node));
  }

  // Each replacement path transfers ownership through ptr_traits::leak.
  ptr_type
  internal_swap (
      typename ptr_traits::ref_type node,
      // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
      ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (!ptr_ns.in_container ());

    auto &node_ns = node_traits::node_state (node);
    LX_DEBUG_ASSERT (node_ns.in_container ());

    // A singleton's predecessor is itself, so replacement needs this special
    // case rather than the two-neighbor rewiring used for longer lists.
    LX_DEBUG_ASSERT (detail::valid_sentinel_ptr (m_head));
    if (detail::is_sentinel_ptr (node_traits::node_state (*m_head).m_next))
      {
        LX_DEBUG_ASSERT (m_head == &node);
        LX_DEBUG_ASSERT (detail::is_sentinel_ptr (node_ns.m_next));
        LX_DEBUG_ASSERT (&node == node_ns.m_prev);

        ptr_ns.m_next = node_ns.m_next;
        ptr_ns.m_prev = ptr_traits::get_raw (ptr);
        node_ns.m_next = nullptr;
        node_ns.m_prev = nullptr;

        m_head = ptr_traits::leak (ptr);
        return ptr_traits::reclaim (&node);
      }

    // Replacing the tail updates head.prev; otherwise update the successor's
    // prev link.  Replacing the head updates m_head; otherwise update the
    // predecessor's next link.
    auto &tgt_prev = detail::is_sentinel_ptr (node_ns.m_next)
                         ? node_traits::node_state (*m_head).m_prev
                         : node_traits::node_state (*node_ns.m_next).m_prev;

    auto &tgt_next = (m_head == &node)
                         ? m_head
                         : node_traits::node_state (*node_ns.m_prev).m_next;

    tgt_next = ptr_traits::leak (ptr);
    tgt_prev = tgt_next;
    detail::swap_trivial (ptr_ns.m_next, node_ns.m_next);
    detail::swap_trivial (ptr_ns.m_prev, node_ns.m_prev);

    return ptr_traits::reclaim (&node);
  }

  raw_ptr_type
  tail () const noexcept
  {
    LX_DEBUG_ASSERT (m_head != nullptr);
    if (detail::is_sentinel_ptr (m_head))
      {
        return m_head;
      }
    return node_traits::node_state (*m_head).m_prev;
  }

  using base::m_head;
  using base::sentinel;

  [[no_unique_address]] detail::size_tracker<ListSizeOrder> m_size_tracker;
};

// List alias that maintains its size for O(1) queries.
template <typename PtrType, typename TagType = default_object_tag,
          typename NodeTraits
          = default_doubly_linked_list_traits<PtrType, TagType>>
using sized_doubly_linked_list
    = doubly_linked_list<PtrType, TagType, size_order::CONSTANT, NodeTraits>;

// Custom-traits alias, defaulting to O(n) size queries.  Custom traits select
// their own node directly and therefore use default_object_tag.
template <typename PtrType, typename NodeTraits,
          size_order ListSizeOrder = size_order::N>
using doubly_linked_list_custom_traits
    = doubly_linked_list<PtrType, default_object_tag, ListSizeOrder,
                         NodeTraits>;

// Container alias for a tagged membership from containable_base_classes.
// Use the same tag as the object's doubly_linked_listable mix-in.  See
// <kbl/intrusive_container_utils.h> for the full multiple-membership example.
template <typename PtrType, typename TagType>
using tagged_doubly_linked_list
    = doubly_linked_list<PtrType, TagType, size_order::N,
                         default_doubly_linked_list_traits<PtrType, TagType>>;

// Tagged mix-in alias that puts the tag before optional node options.
template <typename PtrType, typename TagType,
          node_options Options = node_options::NONE>
using tagged_doubly_linked_listable
    = doubly_linked_listable<PtrType, Options, TagType>;

} // namespace kbl

#endif // KBL_INTRUSIVE_DOUBLE_LIST_H
