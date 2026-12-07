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
// 64-way sparse radix tree with optional per-subtree tag bitmaps and
// pre-allocated lock-safe insertion support.

#ifndef KBL_RADIX_TREE_H
#define KBL_RADIX_TREE_H

#include <stddef.h>
#include <stdint.h>

#include <kbl/ref_ptr.h>
#include <ktl/bit.h>
#include <ktl/concepts.h>
#include <ktl/new.h>
#include <ktl/optional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <lume/status.h>

namespace kbl
{

inline constexpr uint32_t RADIX_SHIFT = 6;
inline constexpr size_t RADIX_SLOTS = size_t{ 1 } << RADIX_SHIFT;
inline constexpr uint64_t RADIX_MASK = RADIX_SLOTS - 1;
inline constexpr uint8_t RADIX_MAX_HEIGHT = 11;
// Worst-case nodes allocated by a single insert (): height 1 -> 11 upward
// growth (10) plus disjoint downward descent from height 11 to leaf (10).
inline constexpr size_t RADIX_MAX_INSERT_NODES = 2 * RADIX_MAX_HEIGHT - 2;

enum class radix_alloc_mode : uint8_t
{
  NOSLEEP,
  SLEEP,
};

template <size_t TagCount> struct radix_node
{
  void *slots[RADIX_SLOTS]{};
  uint64_t occupied_mask = 0;
  uint64_t tags[TagCount]{};
};

template <> struct radix_node<0>
{
  void *slots[RADIX_SLOTS]{};
  uint64_t occupied_mask = 0;
};

template <typename Allocator>
concept radix_node_allocator
    = requires (Allocator &alloc, radix_alloc_mode mode, void *ptr) {
        { alloc.allocate (mode) } noexcept -> ktl::same_as<void *>;
        { alloc.deallocate (ptr) } noexcept -> ktl::same_as<void>;
      };

template <typename T> struct radix_value_traits;

// Non-owning raw pointer specialization.
template <typename T> struct radix_value_traits<T *>
{
  using stored_type = T *;
  using lookup_type = T *;

  static void *
  to_raw (T *ptr) noexcept
  {
    return ptr;
  }

  static T *
  from_raw_borrow (void *raw) noexcept
  {
    return static_cast<T *> (raw);
  }

  static T *
  from_raw_take (void *raw) noexcept
  {
    return static_cast<T *> (raw);
  }

  static bool
  is_null (T *ptr) noexcept
  {
    return ptr == nullptr;
  }
};

// Owning intrusive reference-counted pointer specialization.
template <typename T> struct radix_value_traits<ref_ptr<T>>
{
  using stored_type = ref_ptr<T>;
  using lookup_type = T *;

  static void *
  to_raw (ref_ptr<T> ptr) noexcept
  {
    return export_to_raw_ptr (&ptr);
  }

  static T *
  from_raw_borrow (void *raw) noexcept
  {
    return static_cast<T *> (raw);
  }

  static ref_ptr<T>
  from_raw_take (void *raw) noexcept
  {
    return import_from_raw_ptr<T> (static_cast<T *> (raw));
  }

  static bool
  is_null (const ref_ptr<T> &ptr) noexcept
  {
    return ptr == nullptr;
  }
};

// RAII reserve of pre-allocated radix nodes acquired before entering a
// non-sleeping critical section.  Unused nodes are returned on destruction.
template <radix_node_allocator Allocator, size_t TagCount = 0>
class radix_preload
{
public:
  using node_type = radix_node<TagCount>;

  constexpr radix_preload () noexcept
    requires ktl::default_initializable<Allocator>
  = default;

  constexpr explicit radix_preload (Allocator alloc) noexcept
      : m_alloc (ktl::move (alloc))
  {
  }

  radix_preload (const radix_preload &) = delete;
  radix_preload &operator= (const radix_preload &) = delete;
  radix_preload (radix_preload &&) = delete;
  radix_preload &operator= (radix_preload &&) = delete;

  ~radix_preload () noexcept
  {
    while (m_count > 0)
      {
        --m_count;
        node_type *node = m_nodes[m_count];
        node->~node_type ();
        m_alloc.deallocate (node);
      }
  }

  // Ensures at least `count` nodes (up to RADIX_MAX_INSERT_NODES) are ready.
  [[nodiscard]] lx_status_t
  reserve (size_t count,
           radix_alloc_mode mode = radix_alloc_mode::SLEEP) noexcept
  {
    LX_DEBUG_ASSERT (count <= RADIX_MAX_INSERT_NODES);
    while (m_count < count)
      {
        void *raw = m_alloc.allocate (mode);
        if (raw == nullptr)
          {
            return LX_ERR_NO_MEMORY;
          }
        m_nodes[m_count] = ::new (raw) node_type ();
        ++m_count;
      }
    return LX_OK;
  }

  [[nodiscard]] node_type *
  pop () noexcept
  {
    LX_DEBUG_ASSERT (m_count > 0);
    --m_count;
    return m_nodes[m_count];
  }

  [[nodiscard]] size_t
  available () const noexcept
  {
    return m_count;
  }

private:
  [[no_unique_address]] Allocator m_alloc{};
  node_type *m_nodes[RADIX_MAX_INSERT_NODES]{};
  size_t m_count = 0;
};

// Non-intrusive 64-way sparse radix tree keyed by uint64_t.
//
// External synchronization is required for concurrent access.  Empty subtrees
// are pruned immediately on erasure and root height shrinks automatically.
template <typename T, radix_node_allocator Allocator, size_t TagCount = 0>
class radix_tree
{
public:
  using traits = radix_value_traits<T>;
  using lookup_type = typename traits::lookup_type;
  using node_type = radix_node<TagCount>;

  constexpr radix_tree () noexcept
    requires ktl::default_initializable<Allocator>
  = default;

  constexpr explicit radix_tree (Allocator alloc) noexcept
      : m_alloc (ktl::move (alloc))
  {
  }

  radix_tree (const radix_tree &) = delete;
  radix_tree &operator= (const radix_tree &) = delete;
  radix_tree (radix_tree &&) = delete;
  radix_tree &operator= (radix_tree &&) = delete;

  // Callers must drain all stored entries before destroying the tree.
  ~radix_tree () noexcept
  {
    LX_DEBUG_ASSERT (m_root == nullptr && m_count == 0 && m_height == 0);
  }

  [[nodiscard]] bool
  empty () const noexcept
  {
    return m_root == nullptr;
  }

  [[nodiscard]] size_t
  count () const noexcept
  {
    return m_count;
  }

  [[nodiscard]] uint8_t
  height () const noexcept
  {
    return m_height;
  }

  [[nodiscard]] lookup_type
  lookup (uint64_t key) const noexcept
  {
    if (m_root == nullptr || key > max_key (m_height))
      {
        return nullptr;
      }

    const node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        const size_t idx = slot_index (key, h);
        if ((cur->occupied_mask & (uint64_t{ 1 } << idx)) == 0)
          {
            return nullptr;
          }
        if (h == 1)
          {
            return traits::from_raw_borrow (cur->slots[idx]);
          }
        cur = static_cast<const node_type *> (cur->slots[idx]);
      }

    ktl::unreachable ();
  }

  // Inserts (key, value).  Returns LX_ERR_ALREADY_EXISTS if key is occupied,
  // or LX_ERR_NO_MEMORY on allocation failure with full rollback.
  [[nodiscard]] lx_status_t
  insert (uint64_t key, T value,
          radix_alloc_mode mode = radix_alloc_mode::NOSLEEP) noexcept
  {
    auto acquire = [this, mode] () noexcept -> node_type *
      { return alloc_node (mode); };
    return insert_impl (key, ktl::move (value), acquire);
  }

  // Inserts (key, value) drawing nodes exclusively from `preload`.
  [[nodiscard]] lx_status_t
  insert (uint64_t key, T value,
          radix_preload<Allocator, TagCount> &preload) noexcept
  {
    auto acquire = [&preload] () noexcept -> node_type *
      {
        if (preload.available () == 0)
          {
            return nullptr;
          }
        return preload.pop ();
      };
    return insert_impl (key, ktl::move (value), acquire);
  }

  // Replaces an existing occupied slot in place (zero allocations) and
  // returns the previous value.  Precondition: `key` exists and `new_value`
  // is non-null.
  [[nodiscard]] T
  replace (uint64_t key, T new_value) noexcept
  {
    LX_DEBUG_ASSERT (!traits::is_null (new_value));
    LX_DEBUG_ASSERT (m_root != nullptr && key <= max_key (m_height));

    node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        const size_t idx = slot_index (key, h);
        LX_DEBUG_ASSERT ((cur->occupied_mask & (uint64_t{ 1 } << idx)) != 0);
        if (h == 1)
          {
            T old_value = traits::from_raw_take (cur->slots[idx]);
            cur->slots[idx] = traits::to_raw (ktl::move (new_value));
            return old_value;
          }
        cur = static_cast<node_type *> (cur->slots[idx]);
      }

    ktl::unreachable ();
  }

  // Removes `key` and returns its stored value, or ktl::nullopt if absent.
  [[nodiscard]] ktl::optional<T>
  erase (uint64_t key) noexcept
  {
    if (m_root == nullptr || key > max_key (m_height))
      {
        return ktl::nullopt;
      }

    node_type *path[RADIX_MAX_HEIGHT]{};
    size_t indices[RADIX_MAX_HEIGHT]{};
    uint8_t depth = 0;

    node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        const size_t idx = slot_index (key, h);
        if ((cur->occupied_mask & (uint64_t{ 1 } << idx)) == 0)
          {
            return ktl::nullopt;
          }
        path[depth] = cur;
        indices[depth] = idx;
        ++depth;
        if (h > 1)
          {
            cur = static_cast<node_type *> (cur->slots[idx]);
          }
      }

    return erase_at_path (path, indices, depth);
  }

  // Removes and returns the smallest key and its stored value, or
  // ktl::nullopt if the tree is empty.
  [[nodiscard]] ktl::optional<ktl::pair<uint64_t, T>>
  pop_first () noexcept
  {
    if (m_root == nullptr)
      {
        return ktl::nullopt;
      }

    node_type *path[RADIX_MAX_HEIGHT]{};
    size_t indices[RADIX_MAX_HEIGHT]{};
    uint8_t depth = 0;
    uint64_t key = 0;

    node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        LX_DEBUG_ASSERT (cur->occupied_mask != 0);
        const size_t idx
            = static_cast<size_t> (ktl::countr_zero (cur->occupied_mask));
        key = (key << RADIX_SHIFT) | static_cast<uint64_t> (idx);
        path[depth] = cur;
        indices[depth] = idx;
        ++depth;
        if (h > 1)
          {
            cur = static_cast<node_type *> (cur->slots[idx]);
          }
      }

    T removed = erase_at_path (path, indices, depth);
    return ktl::pair<uint64_t, T> (key, ktl::move (removed));
  }

  void
  set_tag (uint64_t key, size_t tag) noexcept
    requires (TagCount > 0)
  {
    LX_DEBUG_ASSERT (tag < TagCount);
    LX_DEBUG_ASSERT (m_root != nullptr && key <= max_key (m_height));

    node_type *path[RADIX_MAX_HEIGHT]{};
    size_t indices[RADIX_MAX_HEIGHT]{};
    uint8_t depth = 0;

    node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        const size_t idx = slot_index (key, h);
        LX_DEBUG_ASSERT ((cur->occupied_mask & (uint64_t{ 1 } << idx)) != 0);
        path[depth] = cur;
        indices[depth] = idx;
        ++depth;
        if (h > 1)
          {
            cur = static_cast<node_type *> (cur->slots[idx]);
          }
      }

    for (size_t d = depth; d > 0; --d)
      {
        node_type *node = path[d - 1];
        const uint64_t bit = uint64_t{ 1 } << indices[d - 1];
        if ((node->tags[tag] & bit) != 0)
          {
            break;
          }
        node->tags[tag] |= bit;
      }
  }

  void
  clear_tag (uint64_t key, size_t tag) noexcept
    requires (TagCount > 0)
  {
    LX_DEBUG_ASSERT (tag < TagCount);
    LX_DEBUG_ASSERT (m_root != nullptr && key <= max_key (m_height));

    node_type *path[RADIX_MAX_HEIGHT]{};
    size_t indices[RADIX_MAX_HEIGHT]{};
    uint8_t depth = 0;

    node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        const size_t idx = slot_index (key, h);
        LX_DEBUG_ASSERT ((cur->occupied_mask & (uint64_t{ 1 } << idx)) != 0);
        path[depth] = cur;
        indices[depth] = idx;
        ++depth;
        if (h > 1)
          {
            cur = static_cast<node_type *> (cur->slots[idx]);
          }
      }

    size_t d = depth - 1;
    const uint64_t leaf_bit = uint64_t{ 1 } << indices[d];
    if ((path[d]->tags[tag] & leaf_bit) == 0)
      {
        return;
      }
    path[d]->tags[tag] &= ~leaf_bit;

    while (d > 0 && path[d]->tags[tag] == 0)
      {
        const uint64_t parent_bit = uint64_t{ 1 } << indices[d - 1];
        path[d - 1]->tags[tag] &= ~parent_bit;
        --d;
      }
  }

  [[nodiscard]] bool
  get_tag (uint64_t key, size_t tag) const noexcept
    requires (TagCount > 0)
  {
    LX_DEBUG_ASSERT (tag < TagCount);
    if (m_root == nullptr || key > max_key (m_height))
      {
        return false;
      }

    const node_type *cur = m_root;
    for (uint8_t h = m_height; h >= 1; --h)
      {
        const size_t idx = slot_index (key, h);
        const uint64_t bit = uint64_t{ 1 } << idx;
        if ((cur->tags[tag] & bit) == 0)
          {
            return false;
          }
        if (h == 1)
          {
            return true;
          }
        cur = static_cast<const node_type *> (cur->slots[idx]);
      }

    ktl::unreachable ();
  }

  [[nodiscard]] bool
  any_tagged (size_t tag) const noexcept
    requires (TagCount > 0)
  {
    LX_DEBUG_ASSERT (tag < TagCount);
    return m_root != nullptr && m_root->tags[tag] != 0;
  }

  // Calls `fn (key, val)` in ascending key order for every occupied entry in
  // [start_key, end_key_inclusive].  Stops early if `fn` returns false.
  // Callers must not mutate the tree during iteration.
  template <typename Fn>
    requires requires (Fn &&fn, uint64_t key, lookup_type val) {
      { fn (key, val) } -> ktl::convertible_to<bool>;
    }
  void
  for_each_in_range (uint64_t start_key, uint64_t end_key_inclusive,
                     Fn &&fn) const noexcept
  {
    auto &&callback = ktl::forward<Fn> (fn);
    for_each_impl<false> (start_key, end_key_inclusive, 0, callback);
  }

  // Calls `fn (key, val)` in ascending key order for every entry in
  // [start_key, end_key_inclusive] that has `tag` set.
  template <typename Fn>
    requires (TagCount > 0)
             && requires (Fn &&fn, uint64_t key, lookup_type val) {
                  { fn (key, val) } -> ktl::convertible_to<bool>;
                }
  void
  for_each_tagged (uint64_t start_key, uint64_t end_key_inclusive, size_t tag,
                   Fn &&fn) const noexcept
  {
    LX_DEBUG_ASSERT (tag < TagCount);
    auto &&callback = ktl::forward<Fn> (fn);
    for_each_impl<true> (start_key, end_key_inclusive, tag, callback);
  }

private:
  struct iter_frame
  {
    const node_type *node;
    uint64_t base;
    uint64_t mask;
    uint8_t height;
  };

  [[nodiscard]] static constexpr uint32_t
  level_shift (uint8_t height) noexcept
  {
    return static_cast<uint32_t> (height - 1) * RADIX_SHIFT;
  }

  [[nodiscard]] static constexpr size_t
  slot_index (uint64_t key, uint8_t height) noexcept
  {
    return static_cast<size_t> ((key >> level_shift (height)) & RADIX_MASK);
  }

  [[nodiscard]] static constexpr uint64_t
  max_key (uint8_t height) noexcept
  {
    if (height == RADIX_MAX_HEIGHT)
      {
        return UINT64_MAX;
      }
    return (uint64_t{ 1 } << (static_cast<uint32_t> (height) * RADIX_SHIFT))
           - 1;
  }

  [[nodiscard]] static constexpr uint64_t
  subtree_end (uint64_t base, uint8_t height) noexcept
  {
    return base | max_key (height);
  }

  [[nodiscard]] static constexpr uint8_t
  height_for_key (uint64_t key) noexcept
  {
    if (key == 0)
      {
        return 1;
      }
    const uint32_t bits = static_cast<uint32_t> (ktl::bit_width (key));
    return static_cast<uint8_t> ((bits + RADIX_SHIFT - 1) / RADIX_SHIFT);
  }

  [[nodiscard]] node_type *
  alloc_node (radix_alloc_mode mode) noexcept
  {
    void *raw = m_alloc.allocate (mode);
    if (raw == nullptr)
      {
        return nullptr;
      }
    return ::new (raw) node_type ();
  }

  void
  free_node (node_type *node) noexcept
  {
    node->~node_type ();
    m_alloc.deallocate (node);
  }

  template <typename AcquireFn>
  [[nodiscard]] lx_status_t
  insert_impl (uint64_t key, T &&value, AcquireFn &acquire_node) noexcept
  {
    LX_DEBUG_ASSERT (!traits::is_null (value));

    const uint8_t target_height = height_for_key (key);
    node_type *grown_nodes[RADIX_MAX_HEIGHT]{};
    size_t grown_count = 0;

    node_type *new_root = m_root;
    uint8_t new_height = m_height;

    if (new_root == nullptr)
      {
        new_root = acquire_node ();
        if (new_root == nullptr)
          {
            return LX_ERR_NO_MEMORY;
          }
        grown_nodes[grown_count] = new_root;
        ++grown_count;
        new_height = target_height;
      }
    else
      {
        while (new_height < target_height)
          {
            node_type *parent = acquire_node ();
            if (parent == nullptr)
              {
                for (size_t i = 0; i < grown_count; ++i)
                  {
                    free_node (grown_nodes[i]);
                  }
                return LX_ERR_NO_MEMORY;
              }
            parent->slots[0] = new_root;
            parent->occupied_mask = uint64_t{ 1 };
            if constexpr (TagCount > 0)
              {
                for (size_t t = 0; t < TagCount; ++t)
                  {
                    if (new_root->tags[t] != 0)
                      {
                        parent->tags[t] = uint64_t{ 1 };
                      }
                  }
              }
            grown_nodes[grown_count] = parent;
            ++grown_count;
            new_root = parent;
            ++new_height;
          }
      }

    node_type *attach_parent = nullptr;
    size_t attach_idx = 0;
    node_type *chain_nodes[RADIX_MAX_HEIGHT]{};
    size_t chain_count = 0;

    node_type *cur = new_root;
    for (uint8_t h = new_height; h > 1; --h)
      {
        const size_t idx = slot_index (key, h);
        const uint64_t bit = uint64_t{ 1 } << idx;
        if ((cur->occupied_mask & bit) != 0)
          {
            cur = static_cast<node_type *> (cur->slots[idx]);
          }
        else
          {
            node_type *child = acquire_node ();
            if (child == nullptr)
              {
                if (attach_parent != nullptr)
                  {
                    attach_parent->slots[attach_idx] = nullptr;
                    attach_parent->occupied_mask
                        &= ~(uint64_t{ 1 } << attach_idx);
                  }
                for (size_t i = 0; i < chain_count; ++i)
                  {
                    free_node (chain_nodes[i]);
                  }
                for (size_t i = 0; i < grown_count; ++i)
                  {
                    free_node (grown_nodes[i]);
                  }
                return LX_ERR_NO_MEMORY;
              }
            if (attach_parent == nullptr)
              {
                attach_parent = cur;
                attach_idx = idx;
              }
            cur->slots[idx] = child;
            cur->occupied_mask |= bit;
            chain_nodes[chain_count] = child;
            ++chain_count;
            cur = child;
          }
      }

    const size_t leaf_idx = slot_index (key, 1);
    const uint64_t leaf_bit = uint64_t{ 1 } << leaf_idx;
    if ((cur->occupied_mask & leaf_bit) != 0)
      {
        LX_DEBUG_ASSERT (grown_count == 0 && chain_count == 0);
        return LX_ERR_ALREADY_EXISTS;
      }

    cur->slots[leaf_idx] = traits::to_raw (ktl::move (value));
    cur->occupied_mask |= leaf_bit;
    m_root = new_root;
    m_height = new_height;
    ++m_count;
    return LX_OK;
  }

  [[nodiscard]] T
  erase_at_path (node_type *(&path)[RADIX_MAX_HEIGHT],
                 const size_t (&indices)[RADIX_MAX_HEIGHT],
                 uint8_t depth) noexcept
  {
    size_t d = static_cast<size_t> (depth - 1);
    node_type *leaf = path[d];
    const size_t leaf_idx = indices[d];
    const uint64_t leaf_bit = uint64_t{ 1 } << leaf_idx;

    T removed = traits::from_raw_take (leaf->slots[leaf_idx]);
    leaf->slots[leaf_idx] = nullptr;
    leaf->occupied_mask &= ~leaf_bit;
    if constexpr (TagCount > 0)
      {
        for (size_t t = 0; t < TagCount; ++t)
          {
            leaf->tags[t] &= ~leaf_bit;
          }
      }
    --m_count;

    while (d > 0 && path[d]->occupied_mask == 0)
      {
        node_type *empty_node = path[d];
        node_type *parent = path[d - 1];
        const size_t p_idx = indices[d - 1];
        const uint64_t p_bit = uint64_t{ 1 } << p_idx;

        parent->slots[p_idx] = nullptr;
        parent->occupied_mask &= ~p_bit;
        if constexpr (TagCount > 0)
          {
            for (size_t t = 0; t < TagCount; ++t)
              {
                parent->tags[t] &= ~p_bit;
              }
          }
        free_node (empty_node);
        --d;
      }

    if (d == 0 && path[0]->occupied_mask == 0)
      {
        free_node (m_root);
        m_root = nullptr;
        m_height = 0;
        LX_DEBUG_ASSERT (m_count == 0);
        return removed;
      }

    if constexpr (TagCount > 0)
      {
        while (d > 0)
          {
            node_type *child = path[d];
            node_type *parent = path[d - 1];
            const uint64_t p_bit = uint64_t{ 1 } << indices[d - 1];
            bool changed = false;

            for (size_t t = 0; t < TagCount; ++t)
              {
                if (child->tags[t] == 0 && (parent->tags[t] & p_bit) != 0)
                  {
                    parent->tags[t] &= ~p_bit;
                    changed = true;
                  }
              }
            if (!changed)
              {
                break;
              }
            --d;
          }
      }

    while (m_height > 1 && m_root->occupied_mask == uint64_t{ 1 })
      {
        node_type *old_root = m_root;
        m_root = static_cast<node_type *> (old_root->slots[0]);
        --m_height;
        free_node (old_root);
      }

    return removed;
  }

  template <bool Tagged>
  [[nodiscard]] static uint64_t
  compute_slot_mask (const node_type *node, uint64_t base, uint8_t height,
                     uint64_t start_key, uint64_t clamped_end,
                     [[maybe_unused]] size_t tag) noexcept
  {
    const uint32_t shift = level_shift (height);
    const size_t first_idx
        = (start_key <= base)
              ? 0
              : static_cast<size_t> ((start_key - base) >> shift);
    const uint64_t node_end = subtree_end (base, height);
    const size_t last_idx
        = (clamped_end >= node_end)
              ? (RADIX_SLOTS - 1)
              : static_cast<size_t> ((clamped_end - base) >> shift);
    const uint64_t range_mask
        = (UINT64_MAX << first_idx) & (UINT64_MAX >> (63 - last_idx));
    if constexpr (Tagged)
      {
        return node->tags[tag] & range_mask;
      }
    else
      {
        return node->occupied_mask & range_mask;
      }
  }

  template <bool Tagged, typename Fn>
  void
  for_each_impl (uint64_t start_key, uint64_t end_key_inclusive, size_t tag,
                 Fn &fn) const noexcept
  {
    if (m_root == nullptr || start_key > end_key_inclusive)
      {
        return;
      }

    const uint64_t tree_max = max_key (m_height);
    if (start_key > tree_max)
      {
        return;
      }
    const uint64_t clamped_end
        = (end_key_inclusive > tree_max) ? tree_max : end_key_inclusive;

    const uint64_t root_mask = compute_slot_mask<Tagged> (
        m_root, 0, m_height, start_key, clamped_end, tag);
    if (root_mask == 0)
      {
        return;
      }

    iter_frame stack[RADIX_MAX_HEIGHT];
    size_t top = 0;
    stack[top] = iter_frame{ m_root, 0, root_mask, m_height };
    ++top;

    while (top > 0)
      {
        iter_frame &frame = stack[top - 1];
        if (frame.mask == 0)
          {
            --top;
            continue;
          }

        const size_t idx = static_cast<size_t> (ktl::countr_zero (frame.mask));
        frame.mask &= frame.mask - 1;

        const uint32_t shift = level_shift (frame.height);
        const uint64_t child_base = frame.base | (uint64_t{ idx } << shift);

        if (frame.height == 1)
          {
            if (!fn (child_base,
                     traits::from_raw_borrow (frame.node->slots[idx])))
              {
                return;
              }
          }
        else
          {
            const auto *child
                = static_cast<const node_type *> (frame.node->slots[idx]);
            const uint8_t child_height
                = static_cast<uint8_t> (frame.height - 1);
            const uint64_t child_mask = compute_slot_mask<Tagged> (
                child, child_base, child_height, start_key, clamped_end, tag);
            if (child_mask != 0)
              {
                stack[top] = iter_frame{ child, child_base, child_mask,
                                         child_height };
                ++top;
              }
          }
      }
  }

  [[no_unique_address]] Allocator m_alloc{};
  node_type *m_root = nullptr;
  size_t m_count = 0;
  uint8_t m_height = 0;
};

} // namespace kbl

#endif // KBL_RADIX_TREE_H
