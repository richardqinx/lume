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
// Intrusive singly-linked list (O(1) swap/split_after via a shared sentinel).
// Adapted from Zircon's fbl/intrusive_single_list.h.

#ifndef KBL_INTRUSIVE_SINGLE_LIST_H
#define KBL_INTRUSIVE_SINGLE_LIST_H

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

// ---- Usage ----
//
// singly_linked_list is an intrusive container: membership bookkeeping lives
// in each object instead of in separately allocated list entries.  Inserting
// or removing an object therefore needs no bookkeeping allocation or release.
// The list stores pointers, not objects, and supports these pointer types:
//
//   T *                  Raw, unmanaged pointers.
//   ktl::unique_ptr<T>   Managed pointers with unique ownership.
//   kbl::ref_ptr<T>      Managed pointers to reference-counted objects.
//
// Managed lists retain their pointers' ownership semantics.  Clearing or
// destroying a list releases its references and can end an object's lifetime
// if the list held the final reference.  Unmanaged lists do not manage object
// lifetimes: callers must keep objects alive while linked, and destruction
// asserts if an unmanaged list has not first been emptied.
//
// Custom traits let an object belong to multiple lists or other containers.
// Defining different unique_ptr-based list types is possible, but placing the
// same object in several owning lists violates unique ownership.  Default
// traits and singly_linked_listable cover the common single-membership case.
//
// ---- Example: unmanaged objects ----
//
// The allocate_foo and destroy_foo helpers below stand for the caller's kernel
// allocation and reclamation routines; the container itself never allocates.
//
//   class foo : public kbl::singly_linked_listable<foo *>
//   {
//   public:
//     void print () const;
//     // Other object data and operations go here.
//   };
//
//   void example_unmanaged (size_t count)
//   {
//     kbl::singly_linked_list<foo *> list;
//
//     for (size_t i = 0; i < count; ++i)
//       {
//         list.push_front (allocate_foo ());
//       }
//
//     for (const auto &object : list)
//       {
//         object.print ();
//       }
//
//     while (!list.is_empty ())
//       {
//         destroy_foo (list.pop_front ());
//       }
//   }
//
// ---- Example: unique ownership ----
//
// This foo instead derives from singly_linked_listable<ktl::unique_ptr<foo>>.
// Assume allocate_foo succeeds and returns a compatible owning pointer.
//
//   class foo : public kbl::singly_linked_listable<ktl::unique_ptr<foo>>
//   {
//   public:
//     void print () const;
//   };
//
//   void example_unique (size_t count)
//   {
//     kbl::singly_linked_list<ktl::unique_ptr<foo>> list;
//
//     for (size_t i = 0; i < count; ++i)
//       {
//         ktl::unique_ptr<foo> object = allocate_foo ();
//         list.push_front (ktl::move (object));
//       }
//
//     for (const auto &object : list)
//       {
//         object.print ();
//       }
//
//     list.clear (); // Leaving scope would also release all owned objects.
//   }
//
// ---- Example: three memberships with reference-counted pointers ----
//
//   class foo : public kbl::singly_linked_listable<kbl::ref_ptr<foo>>,
//               public kbl::ref_counted<foo>
//   {
//   public:
//     using node_state
//         = kbl::singly_linked_list_node_state<kbl::ref_ptr<foo>>;
//
//     struct type_a_traits
//     {
//       static foo::node_state &node_state (foo &object)
//       {
//         return object.m_type_a_state;
//       }
//     };
//
//     struct type_b_traits
//     {
//       static foo::node_state &node_state (foo &object)
//       {
//         return object.m_type_b_state;
//       }
//     };
//
//     void print () const;
//     // Other object data and operations go here.
//
//   private:
//     friend struct type_a_traits;
//     friend struct type_b_traits;
//     node_state m_type_a_state;
//     node_state m_type_b_state;
//   };
//
//   void example_shared (size_t count)
//   {
//     using default_list = kbl::singly_linked_list<kbl::ref_ptr<foo>>;
//     using type_a_list = kbl::singly_linked_list_custom_traits<
//         kbl::ref_ptr<foo>, foo::type_a_traits>;
//     using type_b_list = kbl::singly_linked_list_custom_traits<
//         kbl::ref_ptr<foo>, foo::type_b_traits>;
//
//     default_list all_objects;
//     type_a_list a_list;
//     type_b_list b_list;
//
//     for (size_t i = 0; i < count; ++i)
//       {
//         kbl::ref_ptr<foo> object = kbl::adopt_ref (allocate_foo ());
//         switch (i & 3)
//           {
//           case 0:
//             break;
//           case 1:
//             a_list.push_front (object);
//             break;
//           case 2:
//             b_list.push_front (object);
//             break;
//           case 3:
//             a_list.push_front (object);
//             b_list.push_front (object);
//             break;
//           }
//         all_objects.push_front (ktl::move (object));
//       }
//
//     // all_objects contains every object.  a_list contains cases 1 and 3;
//     // b_list contains cases 2 and 3.  Iterate each list independently.
//     for (const auto &object : all_objects) { object.print (); }
//     for (const auto &object : a_list) { object.print (); }
//     for (const auto &object : b_list) { object.print (); }
//
//     all_objects.clear (); // Reclaims case 0 objects.
//     a_list.clear ();      // Reclaims case 1 objects.
//     b_list.clear ();      // Reclaims case 2 and 3 objects.
//   }

// Node state required for membership in singly_linked_list<PtrType>.  Every
// object must expose one through its node traits.  See
// default_singly_linked_list_traits for the default implementation.
template <typename PtrType, node_options Options = node_options::NONE>
struct singly_linked_list_node_state
    : public detail::common_node_state_base<
          singly_linked_list_node_state<PtrType, Options>>
{
private:
  using base = detail::common_node_state_base<
      singly_linked_list_node_state<PtrType, Options>>;

public:
  using ptr_type = PtrType;
  using ptr_traits = detail::container_ptr_traits<ptr_type>;
  static constexpr node_options NODE_OPTIONS = Options;

  constexpr singly_linked_list_node_state () noexcept {}

  ~singly_linked_list_node_state ()
  {
    LX_DEBUG_ASSERT (is_valid ());
    if constexpr (!(NODE_OPTIONS & node_options::ALLOW_CLEAR_UNSAFE))
      {
        LX_DEBUG_ASSERT (!in_container ());
      }
  }

  // Delegate copy/move policy enforcement to common_node_state_base.  These
  // operations deliberately do not copy or assign this node's own links.
  singly_linked_list_node_state (const singly_linked_list_node_state &other)
      : base (other)
  {
  }

  singly_linked_list_node_state &
  operator= (const singly_linked_list_node_state &other)
  {
    this->base::operator= (other);
    return *this;
  }

  singly_linked_list_node_state (
      singly_linked_list_node_state &&other) noexcept
      : base (ktl::move (other))
  {
  }

  singly_linked_list_node_state &
  operator= (singly_linked_list_node_state &&other) noexcept
  {
    this->base::operator= (ktl::move (other));
    return *this;
  }

  [[nodiscard]] bool
  is_valid () const noexcept
  {
    return true;
  }

  [[nodiscard]] bool
  in_container () const noexcept
  {
    return m_next != nullptr;
  }

private:
  template <typename, typename, size_order, typename>
  friend class singly_linked_list;

  typename ptr_traits::raw_ptr_type m_next = nullptr;
};

template <typename PtrType, node_options Options, typename TagType>
struct singly_linked_listable;

// Default traits for singly-linked membership.  Custom traits must provide a
// compatible static node_state (value_type &) function.
//
// To use these default traits, an object can:
//   1. Friend default_singly_linked_list_traits and keep a private
//      m_sll_node_state member.
//   2. Expose m_sll_node_state publicly (not recommended).
//   3. Derive from singly_linked_listable, or use containable_base_classes and
//      a tagged singly_linked_listable mix-in (the simplest arrangements).
template <typename PtrType, typename TagType = default_object_tag>
struct default_singly_linked_list_traits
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
        return obj.value_type::m_sll_node_state;
      }
    else
      {
        return obj.template get_containable_by_tag<tag_type> ()
            .m_sll_node_state;
      }
  }

  using node_state_type
      = ktl::decay_t<ktl::invoke_result_t<decltype (node_state),
                                          typename ptr_traits::ref_type>>;
};

// Mix-in that supplies the node state and default-traits friendship.  Derive
// the object from this type to make it usable in a singly-linked list.
template <typename PtrType, node_options Options = node_options::NONE,
          typename TagType = default_object_tag>
struct singly_linked_listable
{
public:
  using ptr_type = PtrType;
  using tag_type = TagType;
  static constexpr node_options NODE_OPTIONS = Options;

  [[nodiscard]] bool
  in_container () const noexcept
  {
    using node = singly_linked_listable<ptr_type, Options, tag_type>;
    return node::m_sll_node_state.in_container ();
  }

private:
  friend struct default_singly_linked_list_traits<ptr_type, tag_type>;
  singly_linked_list_node_state<ptr_type, Options> m_sll_node_state;
};

template <typename PtrType, typename TagType = default_object_tag,
          size_order ListSizeOrder = size_order::N,
          typename NodeTraits
          = default_singly_linked_list_traits<PtrType, TagType>>
class singly_linked_list
{
private:
  // Private declarations for the shared mutable/const iterator implementation.
  template <typename IterTraits> class iterator_impl;
  struct iterator_traits;
  struct const_iterator_traits;

public:
  // Expose the pointer, node, and container traits to callers and checkers.
  static constexpr size_order LIST_SIZE_ORDER = ListSizeOrder;
  using ptr_type = PtrType;
  using tag_type = TagType;
  using node_traits = NodeTraits;

  using ptr_traits = detail::container_ptr_traits<ptr_type>;
  using raw_ptr_type = typename ptr_traits::raw_ptr_type;
  using value_type = typename ptr_traits::value_type;
  using ref_type = typename ptr_traits::ref_type;
  using container_type
      = singly_linked_list<PtrType, TagType, ListSizeOrder, NodeTraits>;

  // Standard forward iterator types; const iterators expose const objects.
  using iterator = iterator_impl<iterator_traits>;
  using const_iterator = iterator_impl<const_iterator_traits>;

  // An arbitrary node cannot be unlinked in O(1) without its predecessor.
  static constexpr bool SUPPORTS_CONSTANT_ORDER_ERASE = false;
  static constexpr bool SUPPORTS_CONSTANT_ORDER_SIZE
      = (ListSizeOrder == size_order::CONSTANT);
  static constexpr bool IS_ASSOCIATIVE = false;
  static constexpr bool IS_SEQUENCED = true;

  // Default construction creates an empty list.  The compile-time checks
  // require compatible pointer ownership and reject direct node removal,
  // which a singly-linked list cannot implement without its predecessor.
  singly_linked_list () noexcept : m_head (sentinel ())
  {
    using node_state = detail::node_state_t<node_traits, ref_type>;

    static_assert (
        ktl::is_same_v<ptr_type, typename node_state::ptr_type>,
        "singly_linked_list pointer type must match its node pointer type");
    static_assert (
        !(node_state::NODE_OPTIONS
          & node_options::ALLOW_REMOVE_FROM_CONTAINER),
        "singly_linked_list does not support ALLOW_REMOVE_FROM_CONTAINER");
  }

  // Transfer all memberships, even for unmanaged pointers.  Delegating to the
  // default constructor also instantiates its pointer and node-option checks.
  singly_linked_list (singly_linked_list &&other_list) noexcept
      : singly_linked_list ()
  {
    swap (other_list);
  }

  // Move assignment releases a managed destination's existing references.
  // An unmanaged destination must already be empty; its objects are not owned.
  singly_linked_list &
  operator= (singly_linked_list &&other_list)
  {
    LX_DEBUG_ASSERT (ptr_traits::IS_MANAGED || is_empty ());
    clear ();
    swap (other_list);
    return *this;
  }

  // Managed lists release their references automatically.  Destroying a
  // nonempty unmanaged list is an error, diagnosed by LX_DEBUG_ASSERT.
  ~singly_linked_list ()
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

  // Standard begin/end and cbegin/cend accessors for forward iteration.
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

  // Construct an iterator from an object that is already a list member.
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

  // Construct an iterator without a container reference.  Use with care:
  // callers must ensure the node's lifetime and hold any required container
  // locks.  Static lock analysis cannot diagnose an unguarded container access
  // through this independently materialized iterator.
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

  // Return true if the list contains no elements, false otherwise.
  [[nodiscard]] bool
  is_empty () const noexcept
  {
    LX_DEBUG_ASSERT (m_head != nullptr);
    return detail::is_sentinel_ptr (m_head);
  }

  // Borrow the first object without removing it.  The list must be nonempty.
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

  // Insert a non-null pointer at the front.  The corresponding node must not
  // already be linked.  Lvalue and rvalue forms copy or transfer ownership.
  void
  push_front (const ptr_type &ptr)
  {
    push_front (ptr_type (ptr));
  }

  // ptr_traits::leak transfers ownership into the list without a move call.
  void
  push_front (
      // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
      ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (!ptr_ns.in_container ());

    ptr_ns.m_next = m_head;
    m_head = ptr_traits::leak (ptr);
    m_size_tracker.inc (1);
  }

  // Insert after iter and return an iterator to the new object.  iter must
  // identify an element of this list, not end () or a default iterator; ptr
  // must be non-null and its corresponding node must not already be linked.
  iterator
  insert_after (const iterator &iter, const ptr_type &ptr)
  {
    return insert_after (iter, ptr_type (ptr));
  }

  // ptr_traits::leak transfers ownership into the list without a move call.
  iterator
  insert_after (
      const iterator &iter,
      // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
      ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (iter.is_valid ());
    LX_DEBUG_ASSERT (ptr != nullptr);

    auto &iter_ns = node_traits::node_state (*iter.m_node);
    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (!ptr_ns.in_container ());

    ptr_ns.m_next = iter_ns.m_next;
    raw_ptr_type new_item = ptr_traits::leak (ptr);
    iter_ns.m_next = new_item;
    m_size_tracker.inc (1);

    // Return an iterator to the newly linked element.
    return make_iterator (*new_item);
  }

  // Remove the first object and transfer its pointer to the caller.  Return
  // a null ptr_type when the list is empty.
  ptr_type
  pop_front ()
  {
    if (is_empty ())
      {
        return ptr_type (nullptr);
      }

    auto &head_ns = node_traits::node_state (*m_head);
    ptr_type ret = ptr_traits::reclaim (m_head);

    m_head = head_ns.m_next;
    head_ns.m_next = nullptr;
    m_size_tracker.dec (1);

    return ret;
  }

  // Unlink every node.  For managed pointer types, release all references held
  // by the list; raw-pointer objects remain the caller's responsibility.
  void
  clear ()
  {
    while (!is_empty ())
      {
        auto &head_ns = node_traits::node_state (*m_head);
        raw_ptr_type tmp = m_head;
        m_head = head_ns.m_next;
        head_ns.m_next = nullptr;
        [[maybe_unused]] auto reclaimed = ptr_traits::reclaim (tmp);
      }
    m_size_tracker.reset ();
  }

  // Reset the container without modifying any current member's node state.
  // Only unmanaged pointers with node_options::ALLOW_CLEAR_UNSAFE may use it;
  // managed pointers would lose their owned references without releasing them.
  //
  // This can be useful when tearing down a pool/slab allocator's free list,
  // but normally clear () is required.  Abandoned nodes still appear linked
  // and must not be reused as ordinary unlinked nodes.  Think carefully before
  // choosing this operation.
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

  // Remove the object after iter and transfer its pointer to the caller.
  // Return a null ptr_type if iter is the last element.  iter must refer to
  // an element of this list, not end () or a default-constructed iterator.
  ptr_type
  erase_next (const iterator &iter)
  {
    LX_DEBUG_ASSERT (iter.is_valid ());
    auto &iter_ns = node_traits::node_state (*iter);

    if (detail::is_sentinel_ptr (iter_ns.m_next))
      {
        return ptr_type (nullptr);
      }

    auto &next_ns = node_traits::node_state (*iter_ns.m_next);
    ptr_type ret = ptr_traits::reclaim (iter_ns.m_next);
    iter_ns.m_next = next_ns.m_next;
    next_ns.m_next = nullptr;
    m_size_tracker.dec (1);
    return ret;
  }

  // Exchange the contents of two lists in constant time.
  void
  swap (singly_linked_list &other) noexcept
  {
    detail::swap_trivial (m_head, other.m_head);
    m_size_tracker.swap (other.m_size_tracker);
  }

  // Count elements in O(n).  Only available with size_order::N; a list that
  // maintains a counter must use size () instead.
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

  // Return the maintained count in O(1), only for size_order::CONSTANT lists.
  [[nodiscard]] size_t
  size () const noexcept
  {
    static_assert (
        ListSizeOrder == size_order::CONSTANT,
        "size() is only allowed for O(1) size lists; use size_slow()");
    return m_size_tracker.count ();
  }

  // Remove the first object satisfying fn and return its pointer, or a null
  // ptr_type if no object matches.  The predicate receives a const reference.
  template <typename UnaryFn>
  ptr_type
  erase_if (UnaryFn fn)
  {
    using const_ref_type = typename ptr_traits::const_ref_type;

    if (is_empty ())
      {
        return ptr_type (nullptr);
      }

    auto iter = begin ();
    if (fn (static_cast<const_ref_type> (*iter)))
      {
        return pop_front ();
      }

    for (auto prev = iter++; iter != end (); prev = iter++)
      {
        if (fn (static_cast<const_ref_type> (*iter)))
          {
            return erase_next (prev);
          }
      }

    return ptr_type (nullptr);
  }

  // Return an iterator to the first object satisfying fn, or end () if none
  // matches.  Both const and mutable iterator forms are provided.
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
  // removed pointer.  If nothing matches, return null and leave ptr alone.
  // ptr must be non-null and its node must not already be linked.
  template <typename UnaryFn>
  ptr_type
  replace_if (UnaryFn fn, const ptr_type &ptr)
  {
    using const_ref_type = typename ptr_traits::const_ref_type;
    LX_DEBUG_ASSERT (ptr != nullptr);

    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (!ptr_ns.in_container ());

    auto iter = begin ();
    if (iter.is_valid ())
      {
        raw_ptr_type *prev_next_ptr = &m_head;
        while (iter.is_valid ())
          {
            auto &iter_ns = node_traits::node_state (*iter);
            if (fn (static_cast<const_ref_type> (*iter)))
              {
                ptr_type new_ref = ptr;
                raw_ptr_type replaced = *prev_next_ptr;
                *prev_next_ptr = ptr_traits::leak (new_ref);
                ptr_ns.m_next = iter_ns.m_next;
                iter_ns.m_next = nullptr;
                return ptr_traits::reclaim (replaced);
              }
            prev_next_ptr = &iter_ns.m_next;
            ++iter;
          }
      }

    return nullptr;
  }

  // Move form of replace_if.  If nothing matches, return the original pointer
  // instead of null, preserving the caller's ownership of the unused object.
  template <typename UnaryFn>
  ptr_type
  replace_if (UnaryFn fn, ptr_type &&ptr)
  {
    using const_ref_type = typename ptr_traits::const_ref_type;
    LX_DEBUG_ASSERT (ptr != nullptr);

    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (!ptr_ns.in_container ());

    auto iter = begin ();
    if (iter.is_valid ())
      {
        raw_ptr_type *prev_next_ptr = &m_head;
        while (iter.is_valid ())
          {
            auto &iter_ns = node_traits::node_state (*iter);
            if (fn (static_cast<const_ref_type> (*iter)))
              {
                raw_ptr_type replaced = *prev_next_ptr;
                *prev_next_ptr = ptr_traits::leak (ptr);
                ptr_ns.m_next = iter_ns.m_next;
                iter_ns.m_next = nullptr;
                return ptr_traits::reclaim (replaced);
              }
            prev_next_ptr = &iter_ns.m_next;
            ++iter;
          }
      }

    return ktl::move (ptr);
  }

  // Split immediately after iter and return the remaining suffix as a new
  // list.  iter must belong to this list; using an element of another list is
  // undefined behavior and may not be detected.  Only size_order::N supports
  // this O(1) operation: counting the detached suffix would require O(n).
  container_type
  split_after (const iterator &iter)
  {
    if (!iter.is_valid ())
      {
        // An invalid iterator cannot name a split point.  With debug asserts
        // disabled, return an empty list without changing this one.
        LX_DEBUG_ASSERT (false);
        return {};
      }
    return split_after (*iter.m_node);
  }

  // Object-reference form of split_after.  obj must likewise be a member of
  // this list; the same ownership and complexity rules apply.
  container_type
  split_after (value_type &obj)
  {
    static_assert (ListSizeOrder == size_order::N,
                   "split_after is not allowed for sized_singly_linked_list");
    auto &a_ns = node_traits::node_state (obj);

    // An unlinked object is invalid.  As with an invalid iterator, leave the
    // list unchanged and return an empty list if debug assertions are off.
    if (!a_ns.in_container ())
      {
        LX_DEBUG_ASSERT (false);
        return {};
      }

    // Splitting after the tail yields an empty suffix.  The shared sentinel
    // can be checked here, but cannot prove which list owns an interior node.
    if (detail::is_sentinel_ptr (a_ns.m_next))
      {
        LX_DEBUG_ASSERT (a_ns.m_next == sentinel ());
        return {};
      }

    // Let A be obj and B its successor.  Only two links change:
    //   ret.m_head becomes B, the new suffix head;
    //   A.m_next becomes sentinel (), making A this list's new tail.
    // All singly-linked lists share their sentinel, so ret's tail needs no
    // fixup.  Finding that tail would otherwise make this operation O(n).
    container_type ret;
    ret.m_head = a_ns.m_next;
    a_ns.m_next = sentinel ();
    return ret;
  }

private:
  // Mutable and const traits select the references exposed by the same
  // forward-iterator implementation.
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

  // Shared forward iterator.  Its link is non-owning; copy_pointer explicitly
  // acquires a managed reference when the pointer traits permit copying.
  template <class IterTraits> class iterator_impl
  {
  public:
    using value_type = typename ptr_traits::value_type;
    using reference = typename IterTraits::ref_type;
    using pointer = typename IterTraits::raw_ptr_type;
    using difference_type = ptrdiff_t;
    using iterator_category = ktl::forward_iterator_tag;

    iterator_impl () noexcept = default;
    iterator_impl (const iterator_impl &other) noexcept = default;
    iterator_impl &operator= (const iterator_impl &other) noexcept = default;

    [[nodiscard]] bool
    is_valid () const noexcept
    {
      return (m_node != nullptr) && !detail::is_sentinel_ptr (m_node);
    }

    [[nodiscard]] bool
    operator== (const iterator_impl &other) const noexcept
    {
      return m_node == other.m_node;
    }

    iterator_impl &
    operator++ () noexcept
    {
      if (!is_valid ())
        {
          return *this;
        }
      m_node = node_traits::node_state (*m_node).m_next;
      return *this;
    }

    iterator_impl
    operator++ (int) noexcept
    {
      iterator_impl ret (*this);
      ++(*this);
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
    friend class singly_linked_list<PtrType, TagType, ListSizeOrder,
                                    NodeTraits>;

    explicit iterator_impl (typename IterTraits::raw_ptr_type node) noexcept
        : m_node (const_cast<typename ptr_traits::raw_ptr_type> (node))
    {
    }

    typename ptr_traits::raw_ptr_type m_node = nullptr;
  };

  // Lists transfer memberships by move; copying a container is not supported.
  singly_linked_list (const singly_linked_list &) = delete;
  singly_linked_list &operator= (const singly_linked_list &) = delete;

  // Singly-linked lists use a shared container-independent sentinel so that
  // swap() and split_after() remain O(1).
  // Unlike a doubly-linked list, no reverse iterator needs to recover the
  // container from its end marker.  A container-specific sentinel would force
  // an O(n) tail search when swapping lists or detaching a suffix.
  //
  // The sentinel is the bit alone, make_sentinel (nullptr), rather than null:
  // null must distinguish an unlinked node from the tail of a nonempty list.
  static raw_ptr_type
  sentinel () noexcept
  {
    return detail::make_sentinel<raw_ptr_type> (nullptr);
  }

  // List topology needs only a head pointer; the optional count is separate.
  raw_ptr_type m_head;
  [[no_unique_address]] detail::size_tracker<ListSizeOrder> m_size_tracker;
};

// Alias for a list that maintains its element count for O(1) size queries.
template <typename PtrType, typename TagType = default_object_tag,
          typename NodeTraits
          = default_singly_linked_list_traits<PtrType, TagType>>
using sized_singly_linked_list
    = singly_linked_list<PtrType, TagType, size_order::CONSTANT, NodeTraits>;

// Custom-traits alias, defaulting to O(n) size queries.  Custom node traits
// use default_object_tag instead of the default traits' tag-based selection.
template <typename PtrType, typename NodeTraits,
          size_order ListSizeOrder = size_order::N>
using singly_linked_list_custom_traits
    = singly_linked_list<PtrType, default_object_tag, ListSizeOrder,
                         NodeTraits>;

// Tagged container for use with containable_base_classes.  Pass the same tag
// used by the object's singly_linked_listable mix-in; see the multi-container
// examples in <kbl/intrusive_container_utils.h>.
template <typename PtrType, typename TagType>
using tagged_singly_linked_list
    = singly_linked_list<PtrType, TagType, size_order::N,
                         default_singly_linked_list_traits<PtrType, TagType>>;

// Tagged mix-in alias that puts the tag before optional node options.
template <typename PtrType, typename TagType,
          node_options Options = node_options::NONE>
using tagged_singly_linked_listable
    = singly_linked_listable<PtrType, Options, TagType>;

} // namespace kbl

#endif // KBL_INTRUSIVE_SINGLE_LIST_H
