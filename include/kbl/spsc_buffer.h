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
 * Adapted from Fuchsia Zircon's lib/spsc_buffer/spsc_buffer.h (BSD-style
 * license).
 */
// Lock-free transactional single-producer, single-consumer ring buffer.

#ifndef KBL_SPSC_BUFFER_H
#define KBL_SPSC_BUFFER_H

#include <ktl/algorithm.h>
#include <ktl/atomic.h>
#include <ktl/bit.h>
#include <ktl/byte.h>
#include <ktl/concepts.h>
#include <ktl/span.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <lume/result.h>
#include <lume/status.h>
#include <stddef.h>
#include <stdint.h>

namespace kbl
{

// Concept for callbacks passed to spsc_buffer::read () to copy data out.
// Signature:
//   lx_status_t fn (uint32_t offset, ktl::span<const ktl::byte> src)
template <typename F>
concept copy_out_function
    = requires (F func, uint32_t offset, ktl::span<const ktl::byte> src) {
        { func (offset, src) } -> ktl::same_as<lx_status_t>;
      };

// Concept for the backing storage allocator used by spsc_buffer.
template <typename T, typename... Args>
concept spsc_allocator
    = requires (uint32_t size, ktl::byte *ptr, Args &&...args) {
        {
          T::allocate (size, ktl::forward<Args> (args)...)
        } -> ktl::same_as<ktl::byte *>;
        { T::free (ptr) } -> ktl::same_as<void>;
      };

// Lock-free, transactional single-producer, single-consumer ring buffer.
//
// Callers must guarantee at most one concurrent reader and one concurrent
// writer.  Writes use a reserve () / write () / commit () transaction
// so records can be serialized in place without an intermediate buffer and
// become visible to the reader atomically on commit ().
//
// Backing storage size must be a power of two <= 2^31 bytes.
// There is no internal serialization of multiple readers or multiple writers.
// init must succeed before read/reserve; the supplied allocator owns backing
// storage until buffer destruction, which must exclude all active operations.
template <typename Allocator, typename... Args>
  requires spsc_allocator<Allocator, Args...>
class spsc_buffer
{
public:
  spsc_buffer () = default;
  ~spsc_buffer ()
  {
    if (m_storage.data () != nullptr)
      {
        Allocator::free (m_storage.data ());
      }
  }

  // A buffer is initialized once and cannot be copied or moved afterward.
  spsc_buffer (const spsc_buffer &) = delete;
  spsc_buffer &operator= (const spsc_buffer &) = delete;
  spsc_buffer (spsc_buffer &&) = delete;
  spsc_buffer &operator= (spsc_buffer &&) = delete;

  // Allocate/bind size bytes of backing storage, a power of two <= 2^31.
  // Reject invalid sizes with LX_ERR_INVALID_ARGS, repeated initialization
  // with LX_ERR_BAD_STATE, and allocation failure with LX_ERR_NO_MEMORY.
  lx_status_t
  init (uint32_t size, Args... args)
  {
    if (size > MAX_STORAGE_SIZE || !ktl::has_single_bit (size))
      {
        return LX_ERR_INVALID_ARGS;
      }
    if (m_storage.data () != nullptr)
      {
        return LX_ERR_BAD_STATE;
      }

    ktl::byte *ptr = Allocator::allocate (size, ktl::forward<Args> (args)...);
    if (ptr == nullptr)
      {
        return LX_ERR_NO_MEMORY;
      }

    m_storage = ktl::span<ktl::byte> (ptr, size);
    return LX_OK;
  }

  // Convenience view of the two logical positions packed into one atomic.
  struct ring_pointers
  {
    uint32_t read;
    uint32_t write;
  };

  // In-place write transaction returned by reserve ().  Writers must fill the
  // entire reserved byte count via write () and call commit () before
  // destruction.
  // The reservation's fixed size lets writers serialize directly into the
  // ring rather than an intermediate buffer.  Overrunning it is a programming
  // error; writing/committing after commit is also invalid.
  class reservation
  {
  public:
    ~reservation () noexcept { LX_DEBUG_ASSERT (m_committed); }

    // No copy or move assignment: the reservation has immutable region/state
    // members and exactly one owner responsible for committing it.
    reservation (const reservation &) = delete;
    reservation &operator= (const reservation &) = delete;
    reservation &operator= (reservation &&) = delete;

    // Move construction transfers that responsibility and disarms the source.
    reservation (reservation &&other) noexcept
        : m_spsc (other.m_spsc), m_initial_pointers (other.m_initial_pointers),
          m_region1 (other.m_region1), m_region2 (other.m_region2),
          m_write_offset (other.m_write_offset),
          m_committed (other.m_committed)
    {
      // Treat the source as committed: further writes/commits are invalid,
      // and its destructor has no outstanding transaction to diagnose.
      other.m_committed = true;
    }

    // Appends bytes into the reserved ring slot across wrap-around if needed.
    void
    write (ktl::span<const ktl::byte> data) noexcept
    {
      LX_DEBUG_ASSERT (!m_committed);

      size_t bytes_to_copy = data.size ();
      size_t region1_copy_amount = 0;

      // Fill the portion before the ring break first.
      if (m_write_offset < m_region1.size ())
        {
          const size_t space_left_in_region1
              = m_region1.size () - m_write_offset;
          region1_copy_amount
              = ktl::min (bytes_to_copy, space_left_in_region1);
          ktl::copy (data.begin (), data.begin () + region1_copy_amount,
                     m_region1.subspan (m_write_offset, region1_copy_amount)
                         .begin ());
          m_write_offset += region1_copy_amount;
          bytes_to_copy -= region1_copy_amount;
        }

      // No second-region access is needed if region1 took the entire write.
      if (bytes_to_copy == 0)
        {
          return;
        }

      // Any remainder belongs after the wrap.  Insufficient space means the
      // caller attempted to write beyond the reserved byte count.
      LX_DEBUG_ASSERT (m_write_offset >= m_region1.size ());
      const size_t region2_offset = m_write_offset - m_region1.size ();
      LX_ASSERT (m_region2.size () >= region2_offset);
      LX_ASSERT ((m_region2.size () - region2_offset) >= bytes_to_copy);
      ktl::copy (data.begin () + region1_copy_amount, data.end (),
                 m_region2.subspan (region2_offset, bytes_to_copy).begin ());
      m_write_offset += bytes_to_copy;
    }

    // Publishes the written bytes to the reader via store-release.
    // Every reserved byte must be written first: otherwise a reader could
    // observe stale contents in unwritten bytes.  Commit is permitted once.
    void
    commit () noexcept
    {
      LX_DEBUG_ASSERT (!m_committed);
      LX_DEBUG_ASSERT (m_write_offset
                       == (m_region1.size () + m_region2.size ()));
      m_spsc->advance_write_pointer (
          m_initial_pointers,
          static_cast<uint32_t> (m_region1.size () + m_region2.size ()));
      m_committed = true;
    }

  private:
    // Only the buffer may construct reservations, with a nonempty first
    // region and a total length no greater than the backing storage limit.
    friend class spsc_buffer;

    reservation (spsc_buffer *spsc, ring_pointers initial_pointers,
                 ktl::span<ktl::byte> r1, ktl::span<ktl::byte> r2) noexcept
        : m_spsc (spsc), m_initial_pointers (initial_pointers), m_region1 (r1),
          m_region2 (r2)
    {
      LX_DEBUG_ASSERT (!r1.empty ());
      LX_DEBUG_ASSERT ((r1.size () + r2.size ()) <= MAX_STORAGE_SIZE);
    }

    spsc_buffer *const m_spsc = nullptr;
    const ring_pointers m_initial_pointers;
    const ktl::span<ktl::byte> m_region1;
    const ktl::span<ktl::byte> m_region2;
    size_t m_write_offset = 0;
    bool m_committed = false;
  };

  // Reserves `size` bytes (> 0) in the ring buffer.  Data written to the
  // returned reservation stays invisible to the reader until commit ().
  // Zero size fails with LX_ERR_INVALID_ARGS.  Requests exceeding capacity
  // or currently free space fail with LX_ERR_NO_SPACE.  Only one producer
  // transaction may be outstanding at a time.
  lx::result<reservation>
  reserve (uint32_t size) noexcept
  {
    if (size == 0)
      {
        return lx::error_result (LX_ERR_INVALID_ARGS);
      }
    if (size > m_storage.size ())
      {
        return lx::error_result (LX_ERR_NO_SPACE);
      }
    const ring_pointers initial_state = load_pointers ();
    if (available_space (initial_state) < size)
      {
        return lx::error_result (LX_ERR_NO_SPACE);
      }

    const uint32_t write_offset = pointer_to_offset (initial_state.write);
    const uint32_t ring_break_distance
        = static_cast<uint32_t> (m_storage.size ()) - write_offset;
    const uint32_t bytes_before_break = ktl::min (size, ring_break_distance);
    const ktl::span<ktl::byte> region1
        = m_storage.subspan (write_offset, bytes_before_break);
    const ktl::span<ktl::byte> region2
        = bytes_before_break < size
              ? m_storage.subspan (0, size - bytes_before_break)
              : ktl::span<ktl::byte>{};
    return lx::ok (reservation (this, initial_state, region1, region2));
  }

  // Copies up to `len` available bytes out through `copy_fn`.
  // If `copy_fn` returns an error, the read pointer is NOT advanced and the
  // bytes remain unread for subsequent calls.
  // copy_fn receives a destination offset and a source span.  It can be called
  // twice across a ring break.  The success result is the byte count copied;
  // a callback error is propagated without advancing the ring's read position.
  //
  // A callback may already have modified part of its destination before an
  // error.  Those side effects are not rolled back, even though all bytes of
  // this read remain available for a subsequent attempt.
  template <copy_out_function CopyFunc>
  lx::result<uint32_t>
  read (CopyFunc copy_fn, uint32_t len)
  {
    const ring_pointers initial_state = load_pointers ();

    const uint32_t available_data
        = spsc_buffer::available_data (initial_state);
    if (available_data == 0 || len == 0)
      {
        return lx::ok (uint32_t{ 0 });
      }
    const uint32_t amount_to_copy = ktl::min (available_data, len);

    // Copy bytes before the ring break, then the wrapped part if needed.
    const uint32_t read_offset = pointer_to_offset (initial_state.read);
    const uint32_t ring_break_distance
        = static_cast<uint32_t> (m_storage.size ()) - read_offset;
    const uint32_t bytes_before_break
        = ktl::min (amount_to_copy, ring_break_distance);
    lx_status_t status
        = copy_fn (0, m_storage.subspan (read_offset, bytes_before_break));
    if (status != LX_OK)
      {
        return lx::error_result (status);
      }

    if (bytes_before_break < amount_to_copy)
      {
        const uint32_t bytes_after_break = amount_to_copy - bytes_before_break;
        status = copy_fn (bytes_before_break,
                          m_storage.subspan (0, bytes_after_break));
        if (status != LX_OK)
          {
            return lx::error_result (status);
          }
      }

    // Publish consumption only after the copy completes, or the producer
    // could reuse and overwrite bytes still being read by this consumer.
    advance_read_pointer (initial_state, amount_to_copy);
    return lx::ok (amount_to_copy);
  }

  // Empties all currently committed bytes (must not run concurrently with
  // read ()).
  // A concurrent writer makes the extent nondeterministic: a drain may consume
  // everything committed, or stop before an in-progress write later commits.
  // Deterministic emptying requires synchronization with both sides.
  void
  drain () noexcept
  {
    const ring_pointers initial_state = load_pointers ();
    const uint32_t avail = available_data (initial_state);
    if (avail == 0)
      {
        return;
      }
    advance_read_pointer (initial_state, avail);
  }

  [[nodiscard]] uint32_t
  capacity () const noexcept
  {
    return static_cast<uint32_t> (m_storage.size ());
  }

private:
  // A power-of-two capacity fitting below 2^32 can be at most 2^31 bytes.
  // Both requirements keep wrapped logical positions convertible to offsets.
  static constexpr uint32_t MAX_STORAGE_SIZE = 1U << 31;

  // pointer % capacity as a mask, since capacity is a power of two.
  [[nodiscard]] uint32_t
  pointer_to_offset (uint32_t pointer) const noexcept
  {
    return pointer & (static_cast<uint32_t> (m_storage.size ()) - 1);
  }

  static constexpr ring_pointers
  split_combined_pointers (uint64_t combined) noexcept
  {
    return {
      .read = static_cast<uint32_t> (combined >> 32),
      .write = static_cast<uint32_t> (combined),
    };
  }

  static constexpr uint64_t
  combine_pointers (const ring_pointers &pointers) noexcept
  {
    return (static_cast<uint64_t> (pointers.read) << 32) | pointers.write;
  }

  // Unsigned subtraction remains valid when the write position wraps at
  // UINT32_MAX; the producer/consumer distance never exceeds capacity.
  static constexpr uint32_t
  available_data (const ring_pointers &pointers) noexcept
  {
    return pointers.write - pointers.read;
  }

  [[nodiscard]] uint32_t
  available_space (const ring_pointers &pointers) const noexcept
  {
    return static_cast<uint32_t> (m_storage.size ())
           - available_data (pointers);
  }

  // Acquire a snapshot paired with the other side's release update.  Observing
  // an updated position also makes preceding data writes/reads visible here.
  [[nodiscard]] ring_pointers
  load_pointers () const noexcept
  {
    return split_combined_pointers (
        m_combined_pointers.load (ktl::memory_order_acquire));
  }

  // Update one half of the combined atomic without losing a concurrent update
  // to the other half.  Failed CAS attempts preserve the observed write half;
  // a changed read half instead diagnoses multiple concurrent consumers.
  // The release publishes completed reads before the producer reuses storage.
  void
  advance_read_pointer (const ring_pointers &initial, uint32_t delta) noexcept
  {
    LX_DEBUG_ASSERT (delta <= available_data (initial));

    const uint32_t target_read = initial.read + delta;
    uint64_t starting = combine_pointers (initial);
    uint64_t target
        = combine_pointers ({ .read = target_read, .write = initial.write });

    while (!m_combined_pointers.compare_exchange_weak (
        starting, target, ktl::memory_order_release,
        ktl::memory_order_relaxed))
      {
        const ring_pointers observed = split_combined_pointers (starting);
        LX_DEBUG_ASSERT_MSG (
            observed.read == initial.read,
            "potential concurrent read detected; expected %u, got %u",
            initial.read, observed.read);
        target = combine_pointers (
            { .read = target_read, .write = observed.write });
      }
  }

  // Symmetric producer update: preserve concurrent consumer progress, diagnose
  // another producer, and release-publish all data before readers observe it.
  void
  advance_write_pointer (const ring_pointers &initial, uint32_t delta) noexcept
  {
    LX_DEBUG_ASSERT (delta <= available_space (initial));

    const uint32_t target_write = initial.write + delta;
    uint64_t starting = combine_pointers (initial);
    uint64_t target
        = combine_pointers ({ .read = initial.read, .write = target_write });

    while (!m_combined_pointers.compare_exchange_weak (
        starting, target, ktl::memory_order_release,
        ktl::memory_order_relaxed))
      {
        const ring_pointers observed = split_combined_pointers (starting);
        LX_DEBUG_ASSERT_MSG (
            observed.write == initial.write,
            "potential concurrent write detected; expected %u, got %u",
            initial.write, observed.write);
        target = combine_pointers (
            { .read = observed.read, .write = target_write });
      }
  }

  // Logical read/write positions occupy the upper/lower 32-bit halves.  They
  // increase modulo 2^32, independently of the physical ring wrap, and remain
  // at most capacity bytes apart.  A single atomic preserves a coherent pair.
  ktl::atomic<uint64_t> m_combined_pointers{ 0 };
  // Allocator-owned power-of-two storage; init establishes its lifetime.
  ktl::span<ktl::byte> m_storage;
};

} // namespace kbl

#endif // KBL_SPSC_BUFFER_H
