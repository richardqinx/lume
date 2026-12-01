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
// Intrusive singly-linked list (O(1) swap and split_after via shared sentinel).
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

template <typename PtrType, typename TagType = default_object_tag>
struct default_singly_linked_list_traits
{
private:
  using value_type = typename detail::container_ptr_traits<PtrType>::value_type;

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

  using node_state_type = ktl::decay_t<
      ktl::invoke_result_t<decltype (node_state), typename ptr_traits::ref_type>>;
};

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
  template <typename IterTraits>
  class iterator_impl;
  struct iterator_traits;
  struct const_iterator_traits;

public:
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

  using iterator = iterator_impl<iterator_traits>;
  using const_iterator = iterator_impl<const_iterator_traits>;

  static constexpr bool SUPPORTS_CONSTANT_ORDER_ERASE = false;
  static constexpr bool SUPPORTS_CONSTANT_ORDER_SIZE
      = (ListSizeOrder == size_order::CONSTANT);
  static constexpr bool IS_ASSOCIATIVE = false;
  static constexpr bool IS_SEQUENCED = true;

  singly_linked_list () noexcept : m_head (sentinel ())
  {
    using node_state = detail::node_state_t<node_traits, ref_type>;

    static_assert (
        ktl::is_same_v<ptr_type, typename node_state::ptr_type>,
        "singly_linked_list pointer type must match its node pointer type");
    static_assert (
        !(node_state::NODE_OPTIONS & node_options::ALLOW_REMOVE_FROM_CONTAINER),
        "singly_linked_list does not support ALLOW_REMOVE_FROM_CONTAINER");
  }

  singly_linked_list (singly_linked_list &&other_list) noexcept
      : singly_linked_list ()
  {
    swap (other_list);
  }

  singly_linked_list &
  operator= (singly_linked_list &&other_list)
  {
    LX_DEBUG_ASSERT (ptr_traits::IS_MANAGED || is_empty ());
    clear ();
    swap (other_list);
    return *this;
  }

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

  [[nodiscard]] iterator
  make_iterator (value_type &obj) noexcept
  {
    LX_DEBUG_ASSERT (node_traits::node_state (obj).in_container ());
    return iterator (&obj);
  }

  [[nodiscard]] const_iterator
  make_iterator (const value_type &obj) const noexcept
  {
    LX_DEBUG_ASSERT (
        node_traits::node_state (const_cast<value_type &> (obj))
            .in_container ());
    return const_iterator (&const_cast<value_type &> (obj));
  }

  [[nodiscard]] static iterator
  materialize_iterator (value_type &obj) noexcept
  {
    LX_DEBUG_ASSERT (node_traits::node_state (obj).in_container ());
    return iterator (&obj);
  }

  [[nodiscard]] static const_iterator
  materialize_iterator (const value_type &obj) noexcept
  {
    LX_DEBUG_ASSERT (
        node_traits::node_state (const_cast<value_type &> (obj))
            .in_container ());
    return const_iterator (&const_cast<value_type &> (obj));
  }

  [[nodiscard]] bool
  is_empty () const noexcept
  {
    LX_DEBUG_ASSERT (m_head != nullptr);
    return detail::is_sentinel_ptr (m_head);
  }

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

  void
  push_front (const ptr_type &ptr)
  {
    push_front (ptr_type (ptr));
  }

  void
  push_front (ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    auto &ptr_ns = node_traits::node_state (*ptr);
    LX_DEBUG_ASSERT (!ptr_ns.in_container ());

    ptr_ns.m_next = m_head;
    m_head = ptr_traits::leak (ptr);
    m_size_tracker.inc (1);
  }

  iterator
  insert_after (const iterator &iter, const ptr_type &ptr)
  {
    return insert_after (iter, ptr_type (ptr));
  }

  iterator
  insert_after (const iterator &iter, ptr_type &&ptr)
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

    return make_iterator (*new_item);
  }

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

  void
  clear_unsafe ()
  {
    static_assert (!ptr_traits::IS_MANAGED,
                   "clear_unsafe is not allowed for managed pointers");
    static_assert (
        node_traits::node_state_type::NODE_OPTIONS
            & node_options::ALLOW_CLEAR_UNSAFE,
        "Container does not support clear_unsafe; add "
        "node_options::ALLOW_CLEAR_UNSAFE to node options");

    m_head = sentinel ();
    m_size_tracker.reset ();
  }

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

  void
  swap (singly_linked_list &other) noexcept
  {
    detail::swap_trivial (m_head, other.m_head);
    m_size_tracker.swap (other.m_size_tracker);
  }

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

  [[nodiscard]] size_t
  size () const noexcept
  {
    static_assert (
        ListSizeOrder == size_order::CONSTANT,
        "size() is only allowed for O(1) size lists; use size_slow()");
    return m_size_tracker.count ();
  }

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

  container_type
  split_after (const iterator &iter)
  {
    if (!iter.is_valid ())
      {
        LX_DEBUG_ASSERT (false);
        return {};
      }
    return split_after (*iter.m_node);
  }

  container_type
  split_after (value_type &obj)
  {
    static_assert (ListSizeOrder == size_order::N,
                   "split_after is not allowed for sized_singly_linked_list");
    auto &a_ns = node_traits::node_state (obj);

    if (!a_ns.in_container ())
      {
        LX_DEBUG_ASSERT (false);
        return {};
      }

    if (detail::is_sentinel_ptr (a_ns.m_next))
      {
        LX_DEBUG_ASSERT (a_ns.m_next == sentinel ());
        return {};
      }

    container_type ret;
    ret.m_head = a_ns.m_next;
    a_ns.m_next = sentinel ();
    return ret;
  }

private:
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

  template <class IterTraits>
  class iterator_impl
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
    operator-> () const noexcept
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

  singly_linked_list (const singly_linked_list &) = delete;
  singly_linked_list &operator= (const singly_linked_list &) = delete;

  // Singly-linked lists use a shared container-independent sentinel so that
  // swap() and split_after() remain O(1).
  static raw_ptr_type
  sentinel () noexcept
  {
    return detail::make_sentinel<raw_ptr_type> (nullptr);
  }

  raw_ptr_type m_head;
  [[no_unique_address]] detail::size_tracker<ListSizeOrder> m_size_tracker;
};

template <typename PtrType, typename TagType = default_object_tag,
          typename NodeTraits
          = default_singly_linked_list_traits<PtrType, TagType>>
using sized_singly_linked_list
    = singly_linked_list<PtrType, TagType, size_order::CONSTANT, NodeTraits>;

template <typename PtrType, typename NodeTraits,
          size_order ListSizeOrder = size_order::N>
using singly_linked_list_custom_traits
    = singly_linked_list<PtrType, default_object_tag, ListSizeOrder,
                         NodeTraits>;

template <typename PtrType, typename TagType>
using tagged_singly_linked_list
    = singly_linked_list<PtrType, TagType, size_order::N,
                         default_singly_linked_list_traits<PtrType, TagType>>;

template <typename PtrType, typename TagType,
          node_options Options = node_options::NONE>
using tagged_singly_linked_listable
    = singly_linked_listable<PtrType, Options, TagType>;

} // namespace kbl

#endif // KBL_INTRUSIVE_SINGLE_LIST_H
