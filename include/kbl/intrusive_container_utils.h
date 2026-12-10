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
// Shared utilities, node options, multi-container tags, sentinel pointers,
// and size trackers for kbl intrusive containers.
// Adapted from Zircon's fbl/intrusive_container_utils.h.

#ifndef KBL_INTRUSIVE_CONTAINER_UTILS_H
#define KBL_INTRUSIVE_CONTAINER_UTILS_H

#include <kbl/intrusive_pointer_traits.h>
#include <ktl/tuple.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>

namespace kbl
{

// Default key traits for associative intrusive containers.
//
// A keyed-object traits class supplies these public static operations:
//
//   get_key (const ObjType &) -> KeyType
//   less_than (const KeyType &, const KeyType &) -> bool
//   equal_to (const KeyType &, const KeyType &) -> bool
//
// The returned key must be compatible with the container's key type and must
// remain unchanged while the object belongs to the container.  Comparisons
// must provide a consistent ordering: less_than and equal_to are transitive,
// equality is symmetric, and neither of two equal keys is less than the other.
// For unequal keys, exactly one direction of less_than must hold.
//
// default_keyed_object_traits uses obj.get_key (), operator<, and operator==.
// A custom traits class can instead extract or
// compare keys without adding those operations to the object or key type.
template <typename KeyType, typename ObjType>
struct default_keyed_object_traits
{
  static KeyType
  get_key (const ObjType &obj)
  {
    return obj.get_key ();
  }

  static bool
  less_than (const KeyType &key1, const KeyType &key2)
  {
    return key1 < key2;
  }

  static bool
  equal_to (const KeyType &key1, const KeyType &key2)
  {
    return key1 == key2;
  }
};

// Compile-time options controlling intrusive node copy/move/removal semantics.
// Pass these options to singly_linked_listable, doubly_linked_listable, or
// wavl_tree_containable, or directly to a node state when using custom traits.
enum class node_options : uint64_t
{
  NONE = 0,

  // Nodes reject copy construction and assignment at compile time by default.
  // Copying their links would make two objects appear to occupy the same
  // position in a container, even though only one is actually linked into it.
  //
  // ALLOW_COPY enables these operations but asserts if either participating
  // node is in a container.  With debug assertions disabled, construction
  // still creates an unlinked node and assignment leaves both nodes' links
  // unchanged.  For example:
  //
  //   my_structure &a = *container.begin ();
  //   my_structure b = a;
  //   my_structure &c = get_structure_reference ();
  //   c = a;
  //
  // a keeps its membership, b is unlinked, and c retains whatever membership
  // it had before assignment.  With assertions enabled, copying from a in
  // this example requires ALLOW_COPY_FROM_CONTAINER instead of ALLOW_COPY.
  //
  // ALLOW_COPY_FROM_CONTAINER permits copying objects that are in containers,
  // without those membership assertions.  It never copies or changes the
  // membership itself; only the containing object's other fields are copied.
  ALLOW_COPY = (uint64_t{ 1 } << 0),
  ALLOW_COPY_FROM_CONTAINER = (uint64_t{ 1 } << 1),

  // The corresponding move operations follow the same rules.  Moving an
  // object never moves its node's container membership to the destination.
  ALLOW_MOVE = (uint64_t{ 1 } << 2),
  ALLOW_MOVE_FROM_CONTAINER = (uint64_t{ 1 } << 3),

  // Convenience combinations of the copy and move options.
  ALLOW_COPY_MOVE = (uint64_t{ 1 } << 0) | (uint64_t{ 1 } << 2),
  ALLOW_COPY_MOVE_FROM_CONTAINER = (uint64_t{ 1 } << 1) | (uint64_t{ 1 } << 3),

  // Allow membership in multiple containers when one or more node types use
  // unique-ownership pointers.  By default, containable_base_classes rejects
  // such combinations: two containers must not both uniquely own an object.
  //
  // A valid use is a central list of unique_ptrs plus a temporary list of raw
  // pointers used by an algorithm.  The caller must ensure that no object is
  // removed from the owning list while the temporary list still refers to it.
  // For example, with caller-supplied tags, lock, and processing functions:
  //
  //   using main_list = kbl::tagged_doubly_linked_list<
  //       ktl::unique_ptr<obj>, main_list_tag>;
  //   using tmp_list = kbl::tagged_singly_linked_list<obj *, tmp_list_tag>;
  //
  //   template <typename Lock>
  //   void do_interesting_things (Lock &all_objects_lock,
  //                               main_list &all_objects)
  //   {
  //     kbl::auto_lock guard (&all_objects_lock);
  //     tmp_list interesting_objects;
  //
  //     for (auto &object : all_objects)
  //       {
  //         if (object_is_interesting (object))
  //           {
  //             interesting_objects.push_front (&object);
  //           }
  //       }
  //
  //     process_interesting_objects (interesting_objects);
  //     interesting_objects.clear ();
  //   }
  //
  // Users must explicitly opt in after considering this lifecycle constraint.
  // The tagged mix-ins used for this arrangement must carry this option where
  // containable_base_classes checks their unique-ownership combination.
  ALLOW_MULTI_CONTAINER_UPTR = (uint64_t{ 1 } << 4),

  // Permit direct removal through the node, without calling container.erase.
  // Only containers that implement direct removal may use this option.
  ALLOW_REMOVE_FROM_CONTAINER = (uint64_t{ 1 } << 5),

  // Enable clear_unsafe on containers of unmanaged pointers.  This abandons
  // membership links rather than unlinking the individual objects.
  ALLOW_CLEAR_UNSAFE = (uint64_t{ 1 } << 6),

  // Reserved for tests; node implementations must ignore these bits.
  RESERVED_BITS = 0xF000000000000000ULL,
};

// Combine options without casts.  Unlike a conventional enum bitwise AND,
// operator& below returns bool to test whether any selected option is present:
//
//   constexpr auto options = node_options::ALLOW_COPY
//                            | node_options::ALLOW_MOVE;
//   if constexpr (options & node_options::ALLOW_COPY) { ... }
constexpr node_options
operator| (node_options a, node_options b) noexcept
{
  return static_cast<node_options> (static_cast<uint64_t> (a)
                                    | static_cast<uint64_t> (b));
}

constexpr bool
operator& (node_options a, node_options b) noexcept
{
  return (static_cast<uint64_t> (a) & static_cast<uint64_t> (b)) != 0;
}

// Identifies the single default node when no explicit container tag is used.
struct default_object_tag
{
};

namespace detail
{

template <typename Head, typename Tuple> struct tuple_prepend;

template <typename Head, typename... Tail>
struct tuple_prepend<Head, ktl::tuple<Tail...>>
{
  using type = ktl::tuple<Head, Tail...>;
};

template <typename Head, typename Tuple>
using tuple_prepend_t = typename tuple_prepend<Head, Tuple>::type;

template <typename... BaseClasses> struct containable_base_class_enumerator;

template <> struct containable_base_class_enumerator<>
{
  using containable_types = ktl::tuple<>;
  using tag_types = ktl::tuple<>;
  static constexpr size_t BASE_CLASS_COUNT = 0;
  static constexpr size_t UNIQUE_PTR_COUNT = 0;
};

template <template <typename, node_options, typename> class Containable,
          typename PtrType, node_options Options, typename TagType,
          typename... Rest>
struct containable_base_class_enumerator<
    Containable<PtrType, Options, TagType>, Rest...>
    : public Containable<PtrType, Options, TagType>,
      public containable_base_class_enumerator<Rest...>
{
  static_assert (!ktl::is_same_v<TagType, default_object_tag>,
                 "Do not use kbl::default_object_tag with "
                 "kbl::containable_base_classes; define a custom tag");
  static_assert ((!ktl::is_same_v<TagType, typename Rest::tag_type> && ...),
                 "All tag types in kbl::containable_base_classes must be "
                 "unique");

  using containable_types = tuple_prepend_t<
      Containable<PtrType, Options, TagType>,
      typename containable_base_class_enumerator<Rest...>::containable_types>;
  using tag_types = tuple_prepend_t<
      TagType, typename containable_base_class_enumerator<Rest...>::tag_types>;

  static constexpr size_t BASE_CLASS_COUNT
      = 1 + containable_base_class_enumerator<Rest...>::BASE_CLASS_COUNT;
  static constexpr size_t UNIQUE_PTR_COUNT
      = (!container_ptr_traits<PtrType>::CAN_COPY ? size_t{ 1 } : size_t{ 0 })
        + containable_base_class_enumerator<Rest...>::UNIQUE_PTR_COUNT;

  static_assert (
      (UNIQUE_PTR_COUNT == 0)
          || ((UNIQUE_PTR_COUNT == 1) && (BASE_CLASS_COUNT == 1))
          || (Options & node_options::ALLOW_MULTI_CONTAINER_UPTR),
      "Unique-ownership pointers cannot be combined with other containers in "
      "kbl::containable_base_classes unless "
      "node_options::ALLOW_MULTI_CONTAINER_UPTR is specified");
};

} // namespace detail

// Allows a single object to reside in multiple intrusive containers
// concurrently via distinct tag types.
//
// Without this helper, each membership needs a separate node-state member and
// a traits class whose node_state function selects that member.  For example,
// the helper can supply the bookkeeping for two trees and one list:
//
//   struct tree_tag_a {};
//   struct tree_tag_b {};
//   struct list_tag {};
//
//   class my_class
//       : public kbl::ref_counted<my_class>,
//         public kbl::containable_base_classes<
//             kbl::tagged_wavl_tree_containable<kbl::ref_ptr<my_class>,
//                                               tree_tag_a>,
//             kbl::tagged_wavl_tree_containable<kbl::ref_ptr<my_class>,
//                                               tree_tag_b>,
//             kbl::singly_linked_listable<my_class *, node_options::NONE,
//                                         list_tag>>
//   {
//     // Object data, get_key (), and other operations go here.
//   };
//
// Use the same tag when declaring the corresponding container:
//
//   kbl::tagged_wavl_tree<uint32_t, kbl::ref_ptr<my_class>, tree_tag_a> tree;
//
// Distinct, caller-defined empty structs are convenient tags.  They
// disambiguate multiple node states, including those using the same container
// and pointer types.  containable_types and tag_types expose ktl::tuple types
// for metaprogramming.  get_containable_by_tag selects a single membership.
//
// Static assertions reject duplicate tags and explicit default_object_tag.
// Combining a unique-ownership membership with others is also rejected unless
// the applicable mix-in opts into node_options::ALLOW_MULTI_CONTAINER_UPTR.
template <typename... BaseClasses> struct containable_base_classes
{
  using enumerator = detail::containable_base_class_enumerator<BaseClasses...>;
  using containable_types = typename enumerator::containable_types;
  using tag_types = typename enumerator::tag_types;

  template <typename Tag, size_t N = 0>
  static constexpr size_t
  tag_index () noexcept
  {
    static_assert (N < ktl::tuple_size_v<containable_types>,
                   "Tag not found in kbl::containable_base_classes");
    using containable_type = ktl::tuple_element_t<N, containable_types>;
    if constexpr (ktl::is_same_v<Tag, typename containable_type::tag_type>)
      {
        return N;
      }
    else
      {
        return tag_index<Tag, N + 1> ();
      }
  }

  template <typename Tag>
  [[nodiscard]] auto &
  get_containable_by_tag () noexcept
  {
    constexpr size_t index = tag_index<Tag> ();
    return ktl::get<index> (m_contained_nodes);
  }

  template <typename Tag>
  [[nodiscard]] const auto &
  get_containable_by_tag () const noexcept
  {
    constexpr size_t index = tag_index<Tag> ();
    return ktl::get<index> (m_contained_nodes);
  }

  containable_types m_contained_nodes;
};

// Free functions avoid ambiguous lookup among multiple containable mix-ins.
// They also avoid requiring callers to spell out
// obj.template get_containable_by_tag<Tag> ().in_container () or the analogous
// remove_from_container expression.  The default tag uses the object's direct
// interface; an explicit tag selects the corresponding contained node.
template <typename TagType = default_object_tag, typename Containable>
[[nodiscard]] inline bool
in_container (const Containable &c) noexcept
{
  if constexpr (ktl::is_same_v<TagType, default_object_tag>)
    {
      return c.in_container ();
    }
  else
    {
      return c.template get_containable_by_tag<TagType> ().in_container ();
    }
}

template <typename TagType = default_object_tag, typename Containable>
inline auto
remove_from_container (Containable &c)
{
  if constexpr (ktl::is_same_v<TagType, default_object_tag>)
    {
      return c.remove_from_container ();
    }
  else
    {
      return c.template get_containable_by_tag<TagType> ()
          .remove_from_container ();
    }
}

// Controls whether a list maintains an O(1) element count (CONSTANT) or
// incurs zero extra storage and computes size in O(N) via size_slow().
// size_order::N has no usable size () accessor.  size_order::CONSTANT adds a
// size_t counter that is updated whenever elements are added or removed.
enum class size_order
{
  N,
  CONSTANT,
};

namespace detail
{

// Select the hash-table bucket's direct-erase implementation.  Buckets with
// constant-time erase can unlink the object directly; other buckets must
// search for it with erase_if, taking O(bucket size) time for linked lists.
template <typename ContainerType, typename Enable = void>
struct direct_erase_utils;

template <typename ContainerType>
struct direct_erase_utils<
    ContainerType,
    ktl::enable_if_t<!ContainerType::SUPPORTS_CONSTANT_ORDER_ERASE>>
{
  using ptr_traits = typename ContainerType::ptr_traits;
  using ptr_type = typename ptr_traits::ptr_type;
  using value_type = typename ptr_traits::value_type;

  static ptr_type
  erase (ContainerType &container, value_type &obj)
  {
    return container.erase_if ([&obj] (const value_type &other) -> bool
                                 { return &obj == &other; });
  }
};

template <typename ContainerType>
struct direct_erase_utils<
    ContainerType,
    ktl::enable_if_t<ContainerType::SUPPORTS_CONSTANT_ORDER_ERASE>>
{
  using ptr_traits = typename ContainerType::ptr_traits;
  using ptr_type = typename ptr_traits::ptr_type;
  using value_type = typename ptr_traits::value_type;

  static ptr_type
  erase (ContainerType &container, value_type &obj)
  {
    return container.erase (obj);
  }
};

// Select the hash-table bucket's erase-by-key implementation.  Associative
// buckets provide their own keyed erase; non-associative buckets use erase_if
// with KeyTraits and search their elements linearly.
template <typename ContainerType, typename KeyTraits, typename Enable = void>
struct key_erase_utils;

template <typename ContainerType, typename KeyTraits>
struct key_erase_utils<ContainerType, KeyTraits,
                       ktl::enable_if_t<!ContainerType::IS_ASSOCIATIVE>>
{
  using ptr_traits = typename ContainerType::ptr_traits;
  using ptr_type = typename ptr_traits::ptr_type;
  using value_type = typename ptr_traits::value_type;

  template <typename KeyType>
  static ptr_type
  erase (ContainerType &container, const KeyType &key)
  {
    return container.erase_if (
        [key] (const value_type &other) -> bool
          { return KeyTraits::equal_to (key, KeyTraits::get_key (other)); });
  }
};

template <typename ContainerType, typename KeyTraits>
struct key_erase_utils<ContainerType, KeyTraits,
                       ktl::enable_if_t<ContainerType::IS_ASSOCIATIVE>>
{
  using ptr_traits = typename ContainerType::ptr_traits;
  using ptr_type = typename ptr_traits::ptr_type;

  template <typename KeyType>
  static ptr_type
  erase (ContainerType &container, const KeyType &key)
  {
    return container.erase (key);
  }
};

// Swap trivially copyable values no larger than 64 bits.
template <typename T>
  requires (ktl::is_trivially_copyable_v<T> && sizeof (T) <= 8)
inline void
swap_trivial (T &a, T &b) noexcept
{
  T tmp = a;
  a = b;
  b = tmp;
}

// Sentinel pointer bit: bit 0 is never set on a valid container address.
//
// Intrusive containers use sentinel values in place of nullptr at internal
// boundaries.  Usually a sentinel is a container pointer with this bit set,
// cast to the element pointer type.  A doubly-linked list stores its sentinel
// in the final element's next link.  An iterator recognizes the end by the bit
// and recovers the container by clearing it, without storing another pointer.
// Singly-linked lists use a shared, container-independent sentinel instead;
// see intrusive_single_list.h for the swap and split rationale.
//
// Sentinels are not valid object pointers.  Never dereference them, reclaim
// them into managed pointers, or return them as element pointers to callers.
// Using bit 0 requires that legitimate container addresses are never odd.
inline constexpr uintptr_t CONTAINER_SENTINEL_BIT = 1U;

// Create a sentinel from a raw pointer, converting to the requested type.
template <typename T, typename U>
  requires ktl::is_pointer_v<T>
inline T
make_sentinel (U *ptr) noexcept
{
  return reinterpret_cast<T> (reinterpret_cast<uintptr_t> (ptr)
                              | CONTAINER_SENTINEL_BIT);
}

// Create the shared sentinel that contains only the sentinel bit.
template <typename T>
  requires ktl::is_pointer_v<T>
inline T
make_sentinel (decltype (nullptr)) noexcept
{
  return reinterpret_cast<T> (CONTAINER_SENTINEL_BIT);
}

// Recover the original pointer from a sentinel, changing its type as needed.
template <typename T, typename U>
  requires ktl::is_pointer_v<T>
inline T
unmake_sentinel (U *sentinel) noexcept
{
  return reinterpret_cast<T> (reinterpret_cast<uintptr_t> (sentinel)
                              & ~CONTAINER_SENTINEL_BIT);
}

// Test whether a pointer carries the sentinel bit.
template <typename T>
[[nodiscard]] inline bool
is_sentinel_ptr (const T *ptr) noexcept
{
  return (reinterpret_cast<uintptr_t> (ptr) & CONTAINER_SENTINEL_BIT) != 0;
}

// A valid element pointer is neither null nor a sentinel.
template <typename T>
[[nodiscard]] inline bool
valid_sentinel_ptr (const T *ptr) noexcept
{
  return ptr != nullptr && !is_sentinel_ptr (ptr);
}

// Extract the node-state and pointer types exposed by TraitClass::node_state.
// Used in compile-time consistency checks and by container checkers.
template <typename TraitClass, typename RefType>
using node_state_t = ktl::decay_t<
    ktl::invoke_result_t<decltype (TraitClass::node_state), RefType>>;

template <typename TraitClass, typename RefType>
using node_ptr_t = typename node_state_t<TraitClass, RefType>::ptr_type;

// Verify [[no_unique_address]] eliminates storage for empty members.
// size_tracker<size_order::N> relies on this standard C++23 attribute rather
// than a compiler-compatibility macro.  The complete object must have nonzero
// size, but the empty member need not increase that size.
struct check_no_unique_address
{
  struct zero_sized
  {
  };
  [[no_unique_address]] zero_sized m_zero;
  uint64_t m_data;
};
static_assert (sizeof (check_no_unique_address) == sizeof (uint64_t),
               "[[no_unique_address]] is not eliminating empty-member size");

// Track a list's size, or deliberately avoid tracking it, according to the
// size_order argument.  Store a tracker with [[no_unique_address]] so that the
// size_order::N specialization does not add storage to its containing list.
// The list implementations also check this property with static assertions.
template <size_order> class size_tracker;

// No counter storage or count accessor exists in this specialization.
// Updates and swaps are no-ops; asking for a count is a compile-time error.
template <> class size_tracker<size_order::N>
{
public:
  constexpr size_tracker () noexcept = default;
  ~size_tracker () = default;

  size_tracker (const size_tracker &) = delete;
  size_tracker &operator= (const size_tracker &) = delete;
  size_tracker (size_tracker &&) = delete;
  size_tracker &operator= (size_tracker &&) = delete;

  void
  inc (size_t) noexcept
  {
  }
  void
  dec (size_t) noexcept
  {
  }
  void
  reset () noexcept
  {
  }
  void
  swap (size_tracker &) noexcept
  {
  }
};

template <> class size_tracker<size_order::CONSTANT>
{
public:
  constexpr size_tracker () noexcept = default;
  ~size_tracker () = default;

  size_tracker (const size_tracker &) = delete;
  size_tracker &operator= (const size_tracker &) = delete;
  size_tracker (size_tracker &&) = delete;
  size_tracker &operator= (size_tracker &&) = delete;

  void
  inc (size_t amt) noexcept
  {
    m_count += amt;
  }
  void
  dec (size_t amt) noexcept
  {
    m_count -= amt;
  }
  void
  reset () noexcept
  {
    m_count = 0;
  }
  void
  swap (size_tracker &other) noexcept
  {
    ktl::swap (m_count, other.m_count);
  }
  [[nodiscard]] size_t
  count () const noexcept
  {
    return m_count;
  }

private:
  size_t m_count = 0;
};

} // namespace detail
} // namespace kbl

#endif // KBL_INTRUSIVE_CONTAINER_UTILS_H
