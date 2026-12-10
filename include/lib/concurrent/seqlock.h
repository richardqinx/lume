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
 * Adapted from Fuchsia Zircon's lib/concurrent/seqlock.h and seqlock.inc.h
 * (BSD-style license).
 */
// Leaf-level, reader-lockless sequence lock for read-mostly small snapshots.

#ifndef CONCURRENT_SEQLOCK_H
#define CONCURRENT_SEQLOCK_H

#include <lib/concurrent/common.h>
#include <lib/concurrent/seqlock_payload.h>
#include <ktl/atomic.h>
#include <lume/assert.h>
#include <lume/thread_annotations.h>
#include <stdint.h>

namespace concurrent
{

struct default_spin_policy
{
  static inline void
  pause () noexcept
  {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause ();
#elif defined(__aarch64__)
    __asm__ volatile ("yield" ::: "memory");
#elif defined(__riscv)
    __asm__ volatile (".insn i 0x0f, 0, x0, x0, 0x010" ::: "memory");
#else
    ktl::atomic_signal_fence (ktl::memory_order_seq_cst);
#endif
  }
};

// Sequence lock for read-mostly, trivially-copyable snapshots paired with
// concurrent::seqlock_payload<T, seqlock<...>>.
//
// Lume concurrency rules: - Leaf lock only: writers must NEVER sleep or
// acquire other locks while
//   holding the sequence lock.
// - If readers may run in HARD_IRQ (e.g., monotonic clock), writers must
//   disable local hardware interrupts around acquire () / release ();
//   otherwise writers must at least disable preemption.
//
// Reader pattern:
//   T snap;
//   bool ok = false;
//   do {
//     auto tok = lock.begin_read_transaction ();
//     payload.read (snap);
//     ok = lock.end_read_transaction (tok);
//   } while (!ok);
template <sync_opt SyncOpt = sync_opt::ACQ_REL_OPS,
          typename SpinPolicy = default_spin_policy>
class TA_CAP ("mutex") seqlock
{
public:
  static constexpr sync_opt SYNC_OPT = SyncOpt;
  static constexpr sync_opt COPY_WRAPPER_SYNC_OPT
      = (SYNC_OPT == sync_opt::ACQ_REL_OPS) ? sync_opt::ACQ_REL_OPS
                                            : sync_opt::NONE;

  static_assert (SYNC_OPT == sync_opt::ACQ_REL_OPS
                     || SYNC_OPT == sync_opt::FENCE,
                 "seqlock requires sync_opt::ACQ_REL_OPS or sync_opt::FENCE");

  using sequence_number = uint32_t;

  class read_transaction_token
  {
  public:
    constexpr read_transaction_token () noexcept : m_seq_num (1) {}
    [[nodiscard]] constexpr sequence_number
    seq_num () const noexcept
    {
      return m_seq_num;
    }

  private:
    friend class seqlock;
    explicit constexpr read_transaction_token (sequence_number num) noexcept
        : m_seq_num (num)
    {
    }
    sequence_number m_seq_num;
  };

  constexpr seqlock () noexcept = default;
  ~seqlock () = default;

  seqlock (const seqlock &) = delete;
  seqlock (seqlock &&) = delete;
  seqlock &operator= (const seqlock &) = delete;
  seqlock &operator= (seqlock &&) = delete;

  [[nodiscard]] sequence_number
  seq_num (ktl::memory_order order = ktl::memory_order_relaxed) const noexcept
  {
    return m_seq_num.load (order);
  }

  // Spins until no writer is active (even seq_num) and returns a token.
  [[nodiscard]] read_transaction_token
  begin_read_transaction () const noexcept TA_ACQ_SHARED ()
  {
    sequence_number cur = 0;
    while (((cur = m_seq_num.load (ktl::memory_order_acquire)) & 1U) != 0)
      {
        SpinPolicy::pause ();
      }
    return read_transaction_token{ cur };
  }

  // Non-blocking attempt to start a read transaction; returns false if a
  // writer is currently active.
  [[nodiscard]] bool
  try_begin_read_transaction (read_transaction_token &out_token) const noexcept
      TA_TRY_ACQ_SHARED (true)
  {
    const sequence_number cur = m_seq_num.load (ktl::memory_order_acquire);
    if ((cur & 1U) != 0)
      {
        return false;
      }
    out_token.m_seq_num = cur;
    return true;
  }

  // Finishes a read transaction. Returns true iff no writer modified the
  // payload since begin_read_transaction () (snapshot is consistent).
  [[nodiscard]] bool
  end_read_transaction (read_transaction_token token) const noexcept
      TA_REL_SHARED ()
  {
    if ((token.m_seq_num & 1U) != 0)
      {
        return false;
      }
    // Match the writer's pre-update release fence before validating sequence.
    if constexpr (SYNC_OPT == sync_opt::FENCE)
      {
        ktl::atomic_thread_fence (ktl::memory_order_acquire);
      }
    return m_seq_num.load (ktl::memory_order_relaxed) == token.m_seq_num;
  }

  // Acquires exclusive write access, spinning until any active writer
  // finishes.
  void
  acquire () noexcept TA_ACQ ()
  {
    for (;;)
      {
        sequence_number expected = 0;
        while (((expected = m_seq_num.load (ktl::memory_order_relaxed)) & 1U)
               != 0)
          {
            SpinPolicy::pause ();
          }
        // Only one writer can turn the observed even sequence into odd.
        // Acquire ordering serializes writers with the previous release.
        if (m_seq_num.compare_exchange_strong (expected, expected + 1,
                                               ktl::memory_order_acquire,
                                               ktl::memory_order_relaxed))
          {
            // Pair with reader-side acquire fences around relaxed payload
            // loads; publish the odd sequence before any payload stores.
            if constexpr (SYNC_OPT == sync_opt::FENCE)
              {
                ktl::atomic_thread_fence (ktl::memory_order_release);
              }
            break;
          }
      }
  }

  // Non-blocking attempt to acquire exclusive write access.
  [[nodiscard]] bool
  try_acquire () noexcept TA_TRY_ACQ (true)
  {
    sequence_number expected = m_seq_num.load (ktl::memory_order_relaxed);
    if ((expected & 1U) != 0)
      {
        return false;
      }
    if (m_seq_num.compare_exchange_strong (expected, expected + 1,
                                           ktl::memory_order_acquire,
                                           ktl::memory_order_relaxed))
      {
        if constexpr (SYNC_OPT == sync_opt::FENCE)
          {
            ktl::atomic_thread_fence (ktl::memory_order_release);
          }
        return true;
      }
    return false;
  }

  // Releases exclusive write access, advancing seq_num to the next even value.
  void
  release () noexcept TA_REL ()
  {
    [[maybe_unused]] const sequence_number before
        = m_seq_num.fetch_add (1, ktl::memory_order_release);
    LX_DEBUG_ASSERT ((before & 1U) != 0);
  }

private:
  ktl::atomic<sequence_number> m_seq_num{ 0 };
};

} // namespace concurrent

#endif // CONCURRENT_SEQLOCK_H
