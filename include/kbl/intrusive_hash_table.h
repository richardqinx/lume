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
// Intrusive chained hash table supporting static and dynamic bucket counts.
// Adapted from Zircon's fbl/intrusive_hash_table.h.

#ifndef KBL_INTRUSIVE_HASH_TABLE_H
#define KBL_INTRUSIVE_HASH_TABLE_H

#include <kbl/intrusive_container_utils.h>
#include <kbl/intrusive_pointer_traits.h>
#include <kbl/intrusive_single_list.h>
#include <ktl/iterator.h>
#include <ktl/limits.h>
#include <ktl/type_traits.h>
#include <ktl/unique_ptr.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace kbl
{

// Static vs. Dynamic bucket initialization.
//
// kbl::hash_table may have its bucket counts and bucket storage determined
// "statically" (at compile time) or "dynamically" (determined at runtime).
// There are some important differences between the two, which this comment
// explains.
//
// * Declaration and Initialization *
//
// In order to declare a hash_table with static bucket storage, provide the
// number of buckets to use as a template parameter of the type.  For example,
// declaring a hash_table using `singly_linked_list` of `ktl::unique_ptr<foo>`
// for buckets, and 107 buckets:
//
//   using key_type = size_t;
//   using ptr_type = ktl::unique_ptr<foo>;
//   using bucket_type = kbl::singly_linked_list<ptr_type>;
//   using hash_type = size_t;
//   using my_hash_table =
//     kbl::hash_table<key_type, ptr_type, bucket_type, hash_type, 107>;
//
//   my_hash_table ht{};
//
// The storage for the buckets is part of the hash_table itself, meaning that
// the object will be rather large, but it can always be default constructed
// without any fear of allocation failure.  Additionally, the hash_table is
// always "valid"; there is never an invalid state for the instance to be in.
//
// The bucket count for a hash_table may also be configured at runtime,
// supporting use cases where the proper "tuned" size of the hash_table's
// bucket array may not be known until runtime.  To do this, pass
// `DYNAMIC_BUCKET_COUNT` (see below) to the type definition of the hash_table,
// and then provide storage for the buckets during construction:
//
//   using my_hash_table =
//     kbl::hash_table<key_type, ptr_type, bucket_type, hash_type,
//                     kbl::DYNAMIC_BUCKET_COUNT>;
//
//   const size_t cnt = get_bucket_count ();
//   auto storage = ktl::unique_ptr<bucket_type[]> (...);
//   my_hash_table ht{ktl::move (storage), cnt};
//
// Providing storage at construction makes the dynamic table valid for its
// entire lifetime.  Its bucket array cannot be released or replaced before
// destruction.  The table itself does not allocate this storage; callers must
// obtain and initialize it through an appropriate kernel allocator.
//
// For cases where storage cannot be provided at construction time, dynamic
// hash_tables also support delayed initialization by passing
// `hash_table_option::DELAYED_INIT` to the constructor, and then calling
// `init(ktl::move(storage), cnt)` exactly once before any other operation:
//
//   my_hash_table ht{kbl::hash_table_option::DELAYED_INIT};
//   ht.init (ktl::move (storage), cnt);
//
// Before init (), the delayed-init instance has no bucket storage.  init ()
// is not idempotent: supply non-null storage and a positive count once only.
// This supports objects whose required bucket count or storage is unavailable
// when the containing object is first constructed.  The safe pre-init queries
// and clearing operations are listed below; all bucket accesses require init.
//
// * Hash function requirements and performance implications *
//
// The easiest way to specify the bucket an object belongs in is to define a
// static `get_hash(const KeyType&)` method on the object.  The default
// `default_hash_traits` takes this value modulo the bucket count.
//
// If a user's hash function is guaranteed to produce a valid bucket index in
// `[0, NumBuckets - 1]`, they can skip the modulus operation by defining
// custom hash traits for a statically-sized hash_table.  Hash tables with
// dynamically defined bucket storage always perform the modulus operation.
//
// Because dynamically-sized hash_tables have an uninitialized state before
// `init()`, operations that access bucket storage assert bucket validity via
// `LX_DEBUG_ASSERT` (while `clear()`, `clear_unsafe()`, `size()`,
// `is_empty()`, and `bucket_count()` are safe to call before `init()`).
inline constexpr size_t DYNAMIC_BUCKET_COUNT = 0;

enum class hash_table_option
{
  DELAYED_INIT,
};

namespace detail
{

inline constexpr size_t DEFAULT_NUM_BUCKETS = 37;

template <typename HashType, typename BucketType, size_t NumBuckets>
class bucket_storage
{
public:
  bucket_storage () = default;
  ~bucket_storage () = default;

  [[nodiscard]] constexpr HashType
  size () const noexcept
  {
    return static_cast<HashType> (NumBuckets);
  }

  [[nodiscard]] BucketType &
  operator[] (size_t ndx) noexcept
  {
    return m_buckets[ndx];
  }

  [[nodiscard]] const BucketType &
  operator[] (size_t ndx) const noexcept
  {
    return m_buckets[ndx];
  }

  BucketType *
  begin () noexcept
  {
    return &m_buckets[0];
  }

  BucketType *
  end () noexcept
  {
    return &m_buckets[NumBuckets];
  }

  const BucketType *
  begin () const noexcept
  {
    return &m_buckets[0];
  }

  const BucketType *
  end () const noexcept
  {
    return &m_buckets[NumBuckets];
  }

  // Static bucket storage is always valid.
  constexpr void
  assert_valid () const noexcept
  {
  }

private:
  static_assert (NumBuckets > 0, "Hash tables must have at least one bucket");
  static_assert (NumBuckets <= ktl::numeric_limits<HashType>::max (),
                 "Too many buckets for HashType");
  BucketType m_buckets[NumBuckets];
};

template <typename HashType, typename BucketType>
class bucket_storage<HashType, BucketType, DYNAMIC_BUCKET_COUNT>
{
public:
  constexpr bucket_storage () noexcept
      : m_buckets (nullptr), m_bucket_count (0)
  {
  }

  bucket_storage (ktl::unique_ptr<BucketType[]> buckets,
                  size_t bucket_count) noexcept
      : m_buckets (ktl::move (buckets)),
        m_bucket_count (static_cast<HashType> (bucket_count))
  {
    LX_ASSERT (m_buckets.get () != nullptr);
    LX_ASSERT (bucket_count > 0);
    LX_ASSERT (bucket_count <= ktl::numeric_limits<HashType>::max ());
  }

  ~bucket_storage () = default;

  [[nodiscard]] constexpr HashType
  size () const noexcept
  {
    return m_bucket_count;
  }

  [[nodiscard]] BucketType &
  operator[] (size_t ndx) noexcept
  {
    return m_buckets[ndx];
  }

  [[nodiscard]] const BucketType &
  operator[] (size_t ndx) const noexcept
  {
    return m_buckets[ndx];
  }

  BucketType *
  begin () noexcept
  {
    return m_buckets.get ();
  }

  BucketType *
  end () noexcept
  {
    return m_buckets.get () + m_bucket_count;
  }

  const BucketType *
  begin () const noexcept
  {
    return m_buckets.get ();
  }

  const BucketType *
  end () const noexcept
  {
    return m_buckets.get () + m_bucket_count;
  }

  // Support for delayed initialization.
  void
  init (ktl::unique_ptr<BucketType[]> buckets, size_t bucket_count) noexcept
  {
    LX_ASSERT (m_buckets.get () == nullptr);
    LX_ASSERT (m_bucket_count == 0);

    LX_ASSERT (buckets.get () != nullptr);
    LX_ASSERT (bucket_count > 0);
    LX_ASSERT (bucket_count <= ktl::numeric_limits<HashType>::max ());

    m_buckets = ktl::move (buckets);
    m_bucket_count = static_cast<HashType> (bucket_count);
  }

  void
  assert_valid () const noexcept
  {
    LX_DEBUG_ASSERT (m_buckets.get () != nullptr && m_bucket_count > 0);
  }

private:
  ktl::unique_ptr<BucketType[]> m_buckets;
  HashType m_bucket_count;
};

} // namespace detail

// default_hash_traits defines a default implementation of traits used to
// define the hash function for a hash table.
//
// At a minimum, a hash traits class must define:
//
//   get_hash(const KeyType&) -> HashType
//
// If the hash table has a compile-time bucket count, the returned value must
// be in [0, NumBuckets - 1].  Users of default_hash_traits only need to
// implement a static `ObjType::get_hash(const KeyType&)` method; for static
// bucket counts, default_hash_traits applies `% NumBuckets` automatically.
// A custom static hash-traits class that already produces valid bucket indices
// avoids this extra division/modulus.  Dynamic tables always apply the modulus
// themselves, even when supplied custom hash traits.
template <typename KeyType, typename ObjType, typename HashType,
          HashType NumBuckets>
struct default_hash_traits
{
  static_assert (ktl::is_unsigned_v<HashType>,
                 "HashType must be an unsigned integer");

  static HashType
  get_hash (const KeyType &key)
  {
    if constexpr (NumBuckets == DYNAMIC_BUCKET_COUNT)
      {
        return static_cast<HashType> (ObjType::get_hash (key));
      }
    else
      {
        return static_cast<HashType> (ObjType::get_hash (key)) % NumBuckets;
      }
  }
};

template <
    typename KeyType, typename PtrType,
    typename BucketType = singly_linked_list<PtrType>,
    typename HashType = size_t,
    HashType NumBuckets = detail::DEFAULT_NUM_BUCKETS,
    typename KeyTraits = default_keyed_object_traits<
        KeyType, typename detail::container_ptr_traits<PtrType>::value_type>,
    typename HashTraits = default_hash_traits<
        KeyType, typename detail::container_ptr_traits<PtrType>::value_type,
        HashType, NumBuckets>>
class hash_table
{
private:
  // Shared implementation parameterized by mutable or const bucket iterators.
  template <typename IterTraits> class iterator_impl;
  struct iterator_traits;
  struct const_iterator_traits;

public:
  // Pointer types/traits.
  using ptr_type = PtrType;
  using ptr_traits = detail::container_ptr_traits<ptr_type>;
  using value_type = typename ptr_traits::value_type;
  using ref_type = typename ptr_traits::ref_type;

  // Key types/traits.
  using key_type = KeyType;
  using key_traits = KeyTraits;

  // Hash types/traits.
  using hash_type = HashType;
  using hash_traits = HashTraits;

  // Bucket types/traits.
  using bucket_type = BucketType;
  using node_traits = typename bucket_type::node_traits;

  // Standard iterator types.
  using iterator = iterator_impl<iterator_traits>;
  using const_iterator = iterator_impl<const_iterator_traits>;

  // Alias for this precise container instantiation.
  using container_type = hash_table<KeyType, PtrType, BucketType, HashType,
                                    NumBuckets, KeyTraits, HashTraits>;

  // Hash tables only support constant order erase if their underlying bucket
  // type does.
  static constexpr bool SUPPORTS_CONSTANT_ORDER_ERASE
      = bucket_type::SUPPORTS_CONSTANT_ORDER_ERASE;
  static constexpr bool SUPPORTS_CONSTANT_ORDER_SIZE = true;
  static constexpr bool IS_ASSOCIATIVE = true;
  static constexpr bool IS_SEQUENCED = false;

  static_assert (ktl::is_unsigned_v<HashType>,
                 "HashType must be an unsigned integer");

  // Default construction is only available with statically stored buckets.
  // The fixed bucket array is part of the table and starts empty and valid.
  constexpr hash_table () noexcept
  {
    static_assert (
        NumBuckets != DYNAMIC_BUCKET_COUNT,
        "Default hash_table constructor cannot be used with "
        "DYNAMIC_BUCKET_COUNT; pass bucket storage to the constructor or "
        "pass hash_table_option::DELAYED_INIT and call init() before use");
    common_static_asserts ();
  }

  // Take ownership of a nonempty array of already constructed empty buckets.
  // This form is only available for DYNAMIC_BUCKET_COUNT tables.
  hash_table (ktl::unique_ptr<BucketType[]> buckets_storage,
              size_t bucket_count) noexcept
      : m_buckets (ktl::move (buckets_storage), bucket_count)
  {
    static_assert (
        NumBuckets == DYNAMIC_BUCKET_COUNT,
        "Dynamic hash_table constructor used with static bucket count");
    common_static_asserts ();
  }

  // Opt into delayed initialization.  Operations needing buckets must wait
  // until init (); see the declaration/initialization notes above.
  explicit constexpr hash_table (hash_table_option) noexcept : m_buckets ()
  {
    static_assert (
        NumBuckets == DYNAMIC_BUCKET_COUNT,
        "Dynamic hash_table constructor used with static bucket count");
    common_static_asserts ();
  }

  // Provide dynamic bucket storage exactly once for a delayed-init table.
  // The pointer must be non-null, bucket_count must be positive and fit in
  // hash_type, and every bucket must initially be empty.
  void
  init (ktl::unique_ptr<BucketType[]> buckets_storage, size_t bucket_count)
  {
    static_assert (NumBuckets == DYNAMIC_BUCKET_COUNT,
                   "hash_table::init cannot be used with static bucket count");
    m_buckets.init (ktl::move (buckets_storage), bucket_count);
  }

  // Managed buckets release their references during destruction.  Unmanaged
  // tables must have been emptied without destroying any still-linked object.
  ~hash_table () { LX_DEBUG_ASSERT (ptr_traits::IS_MANAGED || is_empty ()); }

  // Standard begin/end, cbegin/cend iterator accessors.
  [[nodiscard]] iterator
  begin ()
  {
    m_buckets.assert_valid ();
    return iterator (this, iterator::begin_tag::BEGIN);
  }

  [[nodiscard]] const_iterator
  begin () const
  {
    m_buckets.assert_valid ();
    return const_iterator (this, const_iterator::begin_tag::BEGIN);
  }

  [[nodiscard]] const_iterator
  cbegin () const
  {
    m_buckets.assert_valid ();
    return const_iterator (this, const_iterator::begin_tag::BEGIN);
  }

  [[nodiscard]] iterator
  end ()
  {
    m_buckets.assert_valid ();
    return iterator (this, iterator::end_tag::END);
  }

  [[nodiscard]] const_iterator
  end () const
  {
    m_buckets.assert_valid ();
    return const_iterator (this, const_iterator::end_tag::END);
  }

  [[nodiscard]] const_iterator
  cend () const
  {
    m_buckets.assert_valid ();
    return const_iterator (this, const_iterator::end_tag::END);
  }

  // make_iterator: construct an iterator out of a reference to an object.
  // obj must already be in this table, with the same key it had at insertion.
  [[nodiscard]] iterator
  make_iterator (value_type &obj)
  {
    m_buckets.assert_valid ();
    const hash_type ndx = get_hash (key_traits::get_key (obj));
    return iterator (this, ndx, m_buckets[ndx].make_iterator (obj));
  }

  [[nodiscard]] const_iterator
  make_iterator (const value_type &obj) const
  {
    m_buckets.assert_valid ();
    const hash_type ndx = get_hash (key_traits::get_key (obj));
    return const_iterator (this, ndx, m_buckets[ndx].make_iterator (obj));
  }

  // Insert a non-null, unlinked object.  Its key must not already exist in
  // this table.  If a duplicate is possible, use insert_or_find or
  // insert_or_replace instead of relying on the duplicate-key assertion.
  // Copying and moving forms follow ptr_type's ownership semantics.
  void
  insert (const ptr_type &ptr)
  {
    insert (ptr_type (ptr));
  }

  void
  insert (ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    m_buckets.assert_valid ();

    const key_type key = key_traits::get_key (*ptr);
    bucket_type &bucket = get_bucket (key);

    // Duplicate keys are disallowed.  Debug assert if someone tries to insert
    // an element with a duplicate key; use insert_or_find() when duplicates
    // are possible.
    LX_DEBUG_ASSERT (!find_in_bucket (bucket, key).is_valid ());

    bucket.push_front (ktl::move (ptr));
    ++m_count;
  }

  // insert_or_find
  //
  // Insert the element pointed to by ptr if it is not already in the
  // hash_table, or find the element that ptr collided with instead.
  //
  // `iter` is an optional out parameter pointer to an iterator which will
  // reference either the newly inserted item or the colliding item.
  //
  // Returns true if there was no collision and the item was inserted, or false
  // otherwise.  In the rvalue form, `ptr` is only consumed when inserted; on
  // collision it is left untouched.
  bool
  insert_or_find (const ptr_type &ptr, iterator *iter = nullptr)
  {
    return insert_or_find (ptr_type (ptr), iter);
  }

  bool
  insert_or_find (ptr_type &&ptr, iterator *iter = nullptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    m_buckets.assert_valid ();

    const key_type key = key_traits::get_key (*ptr);
    const hash_type ndx = get_hash (key);
    auto &bucket = m_buckets[ndx];
    auto bucket_iter = find_in_bucket (bucket, key);

    if (bucket_iter.is_valid ())
      {
        if (iter != nullptr)
          {
            *iter = iterator (this, ndx, bucket_iter);
          }
        return false;
      }

    bucket.push_front (ktl::move (ptr));
    ++m_count;
    if (iter != nullptr)
      {
        *iter = iterator (this, ndx, bucket.begin ());
      }
    return true;
  }

  // insert_or_replace
  //
  // Find the element in the hash_table with the same key as *ptr and replace
  // it with ptr, returning the pointer to the replaced element.  If no element
  // shares a key with *ptr, insert ptr and return nullptr.
  ptr_type
  insert_or_replace (const ptr_type &ptr)
  {
    return insert_or_replace (ptr_type (ptr));
  }

  ptr_type
  insert_or_replace (ptr_type &&ptr)
  {
    LX_DEBUG_ASSERT (ptr != nullptr);
    m_buckets.assert_valid ();

    const key_type key = key_traits::get_key (*ptr);
    const hash_type ndx = get_hash (key);
    auto &bucket = m_buckets[ndx];
    auto *orig = ptr_traits::get_raw (ptr);

    ptr_type replaced = bucket.replace_if (
        [key] (const value_type &other) -> bool
          { return key_traits::equal_to (key, key_traits::get_key (other)); },
        ktl::move (ptr));

    if (orig == ptr_traits::get_raw (replaced))
      {
        bucket.push_front (ktl::move (replaced));
        ++m_count;
        return nullptr;
      }

    return replaced;
  }

  // Return the object with an equal key, or this table's end () if absent.
  [[nodiscard]] iterator
  find (const key_type &key)
  {
    m_buckets.assert_valid ();

    const hash_type ndx = get_hash (key);
    auto &bucket = m_buckets[ndx];
    auto bucket_iter = find_in_bucket (bucket, key);

    return bucket_iter.is_valid () ? iterator (this, ndx, bucket_iter)
                                   : iterator (this, iterator::end_tag::END);
  }

  [[nodiscard]] const_iterator
  find (const key_type &key) const
  {
    m_buckets.assert_valid ();

    const hash_type ndx = get_hash (key);
    const auto &bucket = m_buckets[ndx];
    auto bucket_iter = find_in_bucket (bucket, key);

    return bucket_iter.is_valid ()
               ? const_iterator (this, ndx, bucket_iter)
               : const_iterator (this, const_iterator::end_tag::END);
  }

  // Erase the matching key and return its pointer, or null if not found.
  // The appropriate bucket's keyed-erase helper chooses direct lookup or a
  // predicate scan according to the bucket's associative-container support.
  ptr_type
  erase (const key_type &key)
  {
    m_buckets.assert_valid ();

    bucket_type &bucket = get_bucket (key);
    ptr_type ret = detail::key_erase_utils<bucket_type, key_traits>::erase (
        bucket, key);
    if (ret != nullptr)
      {
        --m_count;
      }
    return ret;
  }

  // Erase an element iterator from this table.  An invalid iterator returns
  // null; an iterator to an actual element must not belong to another table.
  ptr_type
  erase (const iterator &iter)
  {
    m_buckets.assert_valid ();

    if (!iter.is_valid ())
      {
        return ptr_type (nullptr);
      }

    return direct_erase (m_buckets[iter.m_bucket_ndx], *iter);
  }

  // Erase this member and transfer its pointer to the caller.  The bucket's
  // traits determine whether direct erase is O(1) or needs a linear search.
  ptr_type
  erase (value_type &obj)
  {
    m_buckets.assert_valid ();
    return direct_erase (get_bucket (obj), obj);
  }

  // clear
  //
  // Clear out all of the hash_table buckets.  For managed pointer types, this
  // releases all references held by the hash_table.  Clearing an uninitialized
  // delayed-init table is safe.
  void
  clear ()
  {
    if (m_buckets.size () == 0)
      {
        m_count = 0;
        return;
      }
    for (auto &e : m_buckets)
      {
        e.clear ();
      }
    m_count = 0;
  }

  // clear_unsafe
  //
  // Perform a clear_unsafe on all buckets and reset the internal count to 0.
  // Only permitted for unmanaged pointer types with ALLOW_CLEAR_UNSAFE.
  // This is also safe before delayed initialization.  It abandons node state
  // rather than unlinking objects; see <kbl/intrusive_single_list.h> for the
  // lifecycle restrictions and think carefully before choosing this operation.
  void
  clear_unsafe ()
  {
    static_assert (!ptr_traits::IS_MANAGED,
                   "clear_unsafe is not allowed for managed pointers");
    static_assert (node_traits::node_state_type::NODE_OPTIONS
                       & node_options::ALLOW_CLEAR_UNSAFE,
                   "Container does not support clear_unsafe; add "
                   "node_options::ALLOW_CLEAR_UNSAFE to node options");

    if (m_buckets.size () == 0)
      {
        m_count = 0;
        return;
      }
    for (auto &e : m_buckets)
      {
        e.clear_unsafe ();
      }
    m_count = 0;
  }

  // Return the bucket count, or zero before delayed initialization.
  [[nodiscard]] hash_type
  bucket_count () const noexcept
  {
    return m_buckets.size ();
  }

  // The element count is always maintained, including before delayed init.
  [[nodiscard]] size_t
  size () const noexcept
  {
    return m_count;
  }

  // An uninitialized delayed-init table also has no elements.
  [[nodiscard]] bool
  is_empty () const noexcept
  {
    return m_count == 0;
  }

  // erase_if
  //
  // Find the first member of the hash table satisfying `fn` and erase it,
  // returning its pointer (or nullptr if none matches).
  template <typename UnaryFn>
  ptr_type
  erase_if (UnaryFn fn)
  {
    m_buckets.assert_valid ();

    if (is_empty ())
      {
        return ptr_type (nullptr);
      }

    for (hash_type i = 0; i < m_buckets.size (); ++i)
      {
        auto &bucket = m_buckets[i];
        if (!bucket.is_empty ())
          {
            ptr_type ret = bucket.erase_if (fn);
            if (ret != nullptr)
              {
                --m_count;
                return ret;
              }
          }
      }

    return ptr_type (nullptr);
  }

  // find_if
  //
  // Find the first member of the hash table satisfying `fn` and return an
  // iterator to it, or end() if none matches.
  template <typename UnaryFn>
  [[nodiscard]] const_iterator
  find_if (UnaryFn fn) const
  {
    m_buckets.assert_valid ();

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
    m_buckets.assert_valid ();

    for (auto iter = begin (); iter.is_valid (); ++iter)
      {
        if (fn (*iter))
          {
            return iter;
          }
      }

    return end ();
  }

private:
  // Mutable iterators use mutable bucket begin/end and object references.
  struct iterator_traits
  {
    using ref_type = typename ptr_traits::ref_type;
    using raw_ptr_type = typename ptr_traits::raw_ptr_type;
    using iter_type = typename bucket_type::iterator;

    static iter_type
    bucket_begin (bucket_type &bucket)
    {
      return bucket.begin ();
    }

    static iter_type
    bucket_end (bucket_type &bucket)
    {
      return bucket.end ();
    }
  };

  // Const iterators use the bucket's const begin/end and object references.
  struct const_iterator_traits
  {
    using ref_type = typename ptr_traits::const_ref_type;
    using raw_ptr_type = typename ptr_traits::const_raw_ptr_type;
    using iter_type = typename bucket_type::const_iterator;

    static iter_type
    bucket_begin (const bucket_type &bucket)
    {
      return bucket.cbegin ();
    }

    static iter_type
    bucket_end (const bucket_type &bucket)
    {
      return bucket.cend ();
    }
  };

  // Iterate within a bucket, skipping empty buckets at each boundary.
  // Decrement is available only when the bucket iterator is bidirectional;
  // C++23 requires clauses exclude it for singly-linked bucket types.
  template <class IterTraits> class iterator_impl
  {
  private:
    using iter_type = typename IterTraits::iter_type;

    template <typename IterCategory>
    static constexpr bool IS_BIDIRECTIONAL
        = ktl::is_base_of_v<ktl::bidirectional_iterator_tag, IterCategory>;

  public:
    using value_type = typename ptr_traits::value_type;
    using reference = typename IterTraits::ref_type;
    using pointer = typename IterTraits::raw_ptr_type;
    using difference_type = ptrdiff_t;
    using iterator_category = typename iter_type::iterator_category;

    iterator_impl () noexcept = default;
    iterator_impl (const iterator_impl &other) noexcept = default;
    iterator_impl &operator= (const iterator_impl &other) noexcept = default;

    [[nodiscard]] bool
    is_valid () const noexcept
    {
      return m_iter.is_valid ();
    }

    [[nodiscard]] bool
    operator== (const iterator_impl &other) const noexcept
    {
      return m_iter == other.m_iter;
    }

    iterator_impl &
    operator++ () noexcept
    {
      if (!is_valid ())
        {
          return *this;
        }
      LX_DEBUG_ASSERT (m_hash_table != nullptr);

      // Advance within the bucket, then seek the next nonempty bucket if this
      // step reached the current bucket's end marker.
      ++m_iter;
      advance_if_invalid_iter ();
      return *this;
    }

    template <typename IterCategory = iterator_category>
      requires IS_BIDIRECTIONAL<IterCategory>
    iterator_impl &
    operator-- () noexcept
    {
      // A default-constructed iterator is unbound and must remain invalid.
      if (m_hash_table == nullptr)
        {
          LX_DEBUG_ASSERT (!is_valid ());
          return *this;
        }

      // Try the preceding element here before searching earlier buckets.
      --m_iter;
      if (m_iter.is_valid ())
        {
          return *this;
        }

      // Crossing a bucket's beginning requires finding a preceding nonempty
      // bucket and taking its final element.
      while (m_bucket_ndx > 0)
        {
          --m_bucket_ndx;
          auto &bucket = get_bucket (m_bucket_ndx);
          if (!bucket.is_empty ())
            {
              m_iter = --IterTraits::bucket_end (bucket);
              LX_DEBUG_ASSERT (m_iter.is_valid ());
              return *this;
            }
        }

      // We stepped before the first element.  Normalize to the table's end
      // representation: the end marker of the final bucket.
      m_bucket_ndx = last_bucket_ndx ();
      m_iter = IterTraits::bucket_end (get_bucket (m_bucket_ndx));
      return *this;
    }

    iterator_impl
    operator++ (int) noexcept
    {
      iterator_impl ret (*this);
      ++(*this);
      return ret;
    }

    template <typename IterCategory = iterator_category>
      requires IS_BIDIRECTIONAL<IterCategory>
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
      return m_iter.copy_pointer ();
    }

    [[nodiscard]] typename IterTraits::ref_type
    operator* () const noexcept
    {
      return m_iter.operator* ();
    }

    [[nodiscard]] typename IterTraits::raw_ptr_type
    operator->() const noexcept
    {
      return m_iter.operator->();
    }

  private:
    friend container_type;

    enum class begin_tag
    {
      BEGIN,
    };
    enum class end_tag
    {
      END,
    };

    iterator_impl (const container_type *ht, begin_tag)
        : m_hash_table (ht), m_bucket_ndx (0),
          m_iter (IterTraits::bucket_begin (get_bucket (0)))
    {
      m_hash_table->m_buckets.assert_valid ();
      advance_if_invalid_iter ();
    }

    iterator_impl (const container_type *ht, end_tag)
        : m_hash_table (ht), m_bucket_ndx (last_bucket_ndx ()),
          m_iter (IterTraits::bucket_end (get_bucket (last_bucket_ndx ())))
    {
      m_hash_table->m_buckets.assert_valid ();
    }

    iterator_impl (const container_type *ht, hash_type bucket_ndx,
                   const iter_type &iter)
        : m_hash_table (ht), m_bucket_ndx (bucket_ndx), m_iter (iter)
    {
      m_hash_table->m_buckets.assert_valid ();
    }

    bucket_type &
    get_bucket (hash_type ndx) noexcept
    {
      return const_cast<container_type *> (m_hash_table)->m_buckets[ndx];
    }

    void
    advance_if_invalid_iter () noexcept
    {
      // An exhausted bucket may be followed by empty buckets.  Select the
      // first remaining element, or the final bucket's end marker if none.
      if (!m_iter.is_valid ())
        {
          while (m_bucket_ndx < last_bucket_ndx ())
            {
              ++m_bucket_ndx;
              auto &bucket = get_bucket (m_bucket_ndx);
              if (!bucket.is_empty ())
                {
                  m_iter = IterTraits::bucket_begin (bucket);
                  LX_DEBUG_ASSERT (m_iter.is_valid ());
                  break;
                }
              else if (m_bucket_ndx == last_bucket_ndx ())
                {
                  m_iter = IterTraits::bucket_end (bucket);
                }
            }
        }
    }

    [[nodiscard]] hash_type
    last_bucket_ndx () const noexcept
    {
      return m_hash_table->bucket_count () - 1;
    }

    const container_type *m_hash_table = nullptr;
    hash_type m_bucket_ndx = 0;
    iter_type m_iter{};
  };

  ptr_type
  direct_erase (bucket_type &bucket, value_type &obj)
  {
    ptr_type ret
        = detail::direct_erase_utils<bucket_type>::erase (bucket, obj);
    if (ret != nullptr)
      {
        --m_count;
      }
    return ret;
  }

  static typename bucket_type::iterator
  find_in_bucket (bucket_type &bucket, const key_type &key)
  {
    return bucket.find_if (
        [key] (const value_type &other) -> bool
          { return key_traits::equal_to (key, key_traits::get_key (other)); });
  }

  static typename bucket_type::const_iterator
  find_in_bucket (const bucket_type &bucket, const key_type &key)
  {
    return bucket.find_if (
        [key] (const value_type &other) -> bool
          { return key_traits::equal_to (key, key_traits::get_key (other)); });
  }

  static constexpr void
  common_static_asserts () noexcept
  {
    using node_state = detail::node_state_t<node_traits, ref_type>;

    // The bucket checks this too, but the table must use the same ownership
    // type as the node whose links it stores.
    static_assert (ktl::is_same_v<ptr_type, typename node_state::ptr_type>,
                   "hash_table pointer type must match its node pointer type");
    // Direct node removal would bypass m_count.  A hash table always tracks
    // its size, so it cannot permit ALLOW_REMOVE_FROM_CONTAINER.
    static_assert (!(node_state::NODE_OPTIONS
                     & node_options::ALLOW_REMOVE_FROM_CONTAINER),
                   "hash_table does not support ALLOW_REMOVE_FROM_CONTAINER");
  }

  // Iterators need access to the table's bucket storage.
  friend iterator;
  friend const_iterator;

  // Hash tables cannot be copied, assigned, or moved.
  hash_table (const hash_table &) = delete;
  hash_table &operator= (const hash_table &) = delete;
  hash_table (hash_table &&) = delete;
  hash_table &operator= (hash_table &&) = delete;

  bucket_type &
  get_bucket (const key_type &key)
  {
    return m_buckets[get_hash (key)];
  }

  bucket_type &
  get_bucket (const value_type &obj)
  {
    return get_bucket (key_traits::get_key (obj));
  }

  hash_type
  get_hash (const key_type &key) const
  {
    if constexpr (NumBuckets == DYNAMIC_BUCKET_COUNT)
      {
        return hash_traits::get_hash (key) % m_buckets.size ();
      }
    else
      {
        return hash_traits::get_hash (key);
      }
  }

  size_t m_count = 0UL;
  detail::bucket_storage<hash_type, bucket_type, NumBuckets> m_buckets;
};

// tagged_hash_table<> is intended for use with containable_base_classes<>.
//
// Derive from containable_base_classes with tagged_singly_linked_listable
// (or tagged_doubly_linked_listable<...>) and pass the matching TagType to
// tagged_hash_table<> so objects can live in multiple intrusive containers
// concurrently.
// See <kbl/intrusive_container_utils.h> for the tag and lifecycle rules.
template <
    typename KeyType, typename PtrType, typename TagType,
    typename BucketType = tagged_singly_linked_list<PtrType, TagType>,
    typename HashType = size_t,
    HashType NumBuckets = detail::DEFAULT_NUM_BUCKETS,
    typename KeyTraits = default_keyed_object_traits<
        KeyType, typename detail::container_ptr_traits<PtrType>::value_type>,
    typename HashTraits = default_hash_traits<
        KeyType, typename detail::container_ptr_traits<PtrType>::value_type,
        HashType, NumBuckets>>
using tagged_hash_table = hash_table<KeyType, PtrType, BucketType, HashType,
                                     NumBuckets, KeyTraits, HashTraits>;

} // namespace kbl

#endif // KBL_INTRUSIVE_HASH_TABLE_H
