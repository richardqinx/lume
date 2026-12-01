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
enum class node_options : uint64_t
{
  NONE = 0,
  ALLOW_COPY = (uint64_t{ 1 } << 0),
  ALLOW_COPY_FROM_CONTAINER = (uint64_t{ 1 } << 1),
  ALLOW_MOVE = (uint64_t{ 1 } << 2),
  ALLOW_MOVE_FROM_CONTAINER = (uint64_t{ 1 } << 3),
  ALLOW_COPY_MOVE = (uint64_t{ 1 } << 0) | (uint64_t{ 1 } << 2),
  ALLOW_COPY_MOVE_FROM_CONTAINER = (uint64_t{ 1 } << 1) | (uint64_t{ 1 } << 3),
  ALLOW_MULTI_CONTAINER_UPTR = (uint64_t{ 1 } << 4),
  ALLOW_REMOVE_FROM_CONTAINER = (uint64_t{ 1 } << 5),
  ALLOW_CLEAR_UNSAFE = (uint64_t{ 1 } << 6),
  RESERVED_BITS = 0xF000000000000000ULL,
};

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

struct default_object_tag
{
};

namespace detail
{

template <typename Head, typename Tuple>
struct tuple_prepend;

template <typename Head, typename... Tail>
struct tuple_prepend<Head, ktl::tuple<Tail...>>
{
  using type = ktl::tuple<Head, Tail...>;
};

template <typename Head, typename Tuple>
using tuple_prepend_t = typename tuple_prepend<Head, Tuple>::type;

template <typename... BaseClasses>
struct containable_base_class_enumerator;

template <>
struct containable_base_class_enumerator<>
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
      = (!container_ptr_traits<PtrType>::CAN_COPY ? size_t{1} : size_t{0})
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
template <typename... BaseClasses>
struct containable_base_classes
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
    constexpr size_t INDEX = tag_index<Tag> ();
    return ktl::get<INDEX> (m_contained_nodes);
  }

  template <typename Tag>
  [[nodiscard]] const auto &
  get_containable_by_tag () const noexcept
  {
    constexpr size_t INDEX = tag_index<Tag> ();
    return ktl::get<INDEX> (m_contained_nodes);
  }

  containable_types m_contained_nodes;
};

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
enum class size_order
{
  N,
  CONSTANT,
};

namespace detail
{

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
    return container.erase_if (
        [&obj] (const value_type &other) -> bool { return &obj == &other; });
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
    return container.erase_if ([key] (const value_type &other) -> bool {
      return KeyTraits::equal_to (key, KeyTraits::get_key (other));
    });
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
inline constexpr uintptr_t CONTAINER_SENTINEL_BIT = 1U;

template <typename T, typename U>
  requires ktl::is_pointer_v<T>
inline T
make_sentinel (U *ptr) noexcept
{
  return reinterpret_cast<T> (reinterpret_cast<uintptr_t> (ptr)
                              | CONTAINER_SENTINEL_BIT);
}

template <typename T>
  requires ktl::is_pointer_v<T>
inline T
make_sentinel (decltype (nullptr)) noexcept
{
  return reinterpret_cast<T> (CONTAINER_SENTINEL_BIT);
}

template <typename T, typename U>
  requires ktl::is_pointer_v<T>
inline T
unmake_sentinel (U *sentinel) noexcept
{
  return reinterpret_cast<T> (reinterpret_cast<uintptr_t> (sentinel)
                              & ~CONTAINER_SENTINEL_BIT);
}

template <typename T>
[[nodiscard]] inline bool
is_sentinel_ptr (const T *ptr) noexcept
{
  return (reinterpret_cast<uintptr_t> (ptr) & CONTAINER_SENTINEL_BIT) != 0;
}

template <typename T>
[[nodiscard]] inline bool
valid_sentinel_ptr (const T *ptr) noexcept
{
  return ptr != nullptr && !is_sentinel_ptr (ptr);
}

template <typename TraitClass, typename RefType>
using node_state_t = ktl::decay_t<
    ktl::invoke_result_t<decltype (TraitClass::node_state), RefType>>;

template <typename TraitClass, typename RefType>
using node_ptr_t = typename node_state_t<TraitClass, RefType>::ptr_type;

// Verify [[no_unique_address]] eliminates storage for empty members.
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

template <size_order>
class size_tracker;

template <>
class size_tracker<size_order::N>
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

template <>
class size_tracker<size_order::CONSTANT>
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
