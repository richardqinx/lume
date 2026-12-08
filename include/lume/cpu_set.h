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
// Logical CPU identifiers, cache-line constants, and multi-CPU bitmaps.

#ifndef LUME_CPU_SET_H
#define LUME_CPU_SET_H

#include <stddef.h>
#include <stdint.h>

#include <kbl/bit_set.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <ktl/bit.h>
#include <ktl/optional.h>
#include <lume/assert.h>

using cpu_id_t = uint32_t;

inline constexpr cpu_id_t CPU_ID_INVALID = UINT32_MAX;

#ifdef CONFIG_NR_CPUS
inline constexpr size_t MAX_CPUS = CONFIG_NR_CPUS;
#else
inline constexpr size_t MAX_CPUS = 64;
#endif

#ifdef CONFIG_CACHE_LINE_SIZE
inline constexpr size_t CACHE_LINE_SIZE = CONFIG_CACHE_LINE_SIZE;
#else
inline constexpr size_t CACHE_LINE_SIZE = 64;
#endif

static_assert (MAX_CPUS >= 1
               && MAX_CPUS < static_cast<size_t> (CPU_ID_INVALID));
static_assert (CACHE_LINE_SIZE >= 64
               && (CACHE_LINE_SIZE & (CACHE_LINE_SIZE - 1)) == 0);

// Value-type CPU bitmap backed by kbl::bit_set<MAX_CPUS>.
class cpu_set
{
public:
  static constexpr size_t BITS_PER_WORD = 64;
  static constexpr size_t WORD_COUNT = kbl::bit_set<MAX_CPUS>::word_count ();

  constexpr cpu_set () noexcept = default;

  [[nodiscard]] static constexpr cpu_set
  single (cpu_id_t cpu) noexcept
  {
    cpu_set s;
    s.set (cpu);
    return s;
  }

  constexpr void
  set (cpu_id_t cpu) noexcept
  {
    LX_DEBUG_ASSERT (cpu < MAX_CPUS);
    m_bits.set (cpu);
  }

  constexpr void
  clear (cpu_id_t cpu) noexcept
  {
    LX_DEBUG_ASSERT (cpu < MAX_CPUS);
    m_bits.clear (cpu);
  }

  constexpr void
  reset () noexcept
  {
    m_bits.reset ();
  }

  [[nodiscard]] constexpr bool
  test (cpu_id_t cpu) const noexcept
  {
    LX_DEBUG_ASSERT (cpu < MAX_CPUS);
    return m_bits.test (cpu);
  }

  [[nodiscard]] constexpr bool
  any () const noexcept
  {
    return m_bits.any ();
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return m_bits.none ();
  }

  [[nodiscard]] constexpr size_t
  count () const noexcept
  {
    return m_bits.count ();
  }

  [[nodiscard]] constexpr ktl::optional<cpu_id_t>
  find_first () const noexcept
  {
    auto bit = m_bits.find_first_set ();
    if (!bit)
      {
        return ktl::nullopt;
      }
    return static_cast<cpu_id_t> (*bit);
  }

  [[nodiscard]] constexpr cpu_set
  without (cpu_id_t cpu) const noexcept
  {
    cpu_set copy = *this;
    copy.clear (cpu);
    return copy;
  }

  // Iterates all set CPUs in ascending cpu_id order in O(WORD_COUNT + popcnt).
  template <typename Fn>
  constexpr void
  for_each (Fn fn) const noexcept
  {
    for (size_t w = 0; w < WORD_COUNT; ++w)
      {
        uint64_t bits = m_bits.word (w);
        while (bits != 0)
          {
            const uint32_t bit
                = static_cast<uint32_t> (ktl::countr_zero (bits));
            fn (static_cast<cpu_id_t> (w * BITS_PER_WORD + bit));
            bits &= (bits - 1);
          }
      }
  }

  constexpr cpu_set &
  operator&= (const cpu_set &rhs) noexcept
  {
    m_bits &= rhs.m_bits;
    return *this;
  }

  constexpr cpu_set &
  operator|= (const cpu_set &rhs) noexcept
  {
    m_bits |= rhs.m_bits;
    return *this;
  }

  constexpr cpu_set &
  operator^= (const cpu_set &rhs) noexcept
  {
    m_bits ^= rhs.m_bits;
    return *this;
  }

  [[nodiscard]] friend constexpr cpu_set
  operator& (cpu_set lhs, const cpu_set &rhs) noexcept
  {
    lhs &= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr cpu_set
  operator| (cpu_set lhs, const cpu_set &rhs) noexcept
  {
    lhs |= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr cpu_set
  operator^ (cpu_set lhs, const cpu_set &rhs) noexcept
  {
    lhs ^= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr bool
  operator== (const cpu_set &lhs, const cpu_set &rhs) noexcept
  {
    return lhs.m_bits == rhs.m_bits;
  }

private:
  friend class atomic_cpu_set;
  kbl::bit_set<MAX_CPUS> m_bits{};
};

// Lock-free per-word atomic CPU bitmap for concurrent online/active tracking.
// Note: snapshot () performs independent per-word atomic loads and does NOT
// provide a cross-word linearizable snapshot when MAX_CPUS > 64.
class atomic_cpu_set
{
public:
  static constexpr size_t BITS_PER_WORD = 64;
  static constexpr size_t WORD_COUNT = cpu_set::WORD_COUNT;
  static_assert (ktl::atomic<uint64_t>::is_always_lock_free);

  constexpr atomic_cpu_set () noexcept = default;
  atomic_cpu_set (const atomic_cpu_set &) = delete;
  atomic_cpu_set &operator= (const atomic_cpu_set &) = delete;

  void
  set_bit (cpu_id_t cpu,
           ktl::memory_order order = ktl::memory_order_seq_cst) noexcept
  {
    LX_DEBUG_ASSERT (cpu < MAX_CPUS);
    m_words[cpu / BITS_PER_WORD].fetch_or (
        uint64_t{ 1 } << (cpu % BITS_PER_WORD), order);
  }

  void
  clear_bit (cpu_id_t cpu,
             ktl::memory_order order = ktl::memory_order_seq_cst) noexcept
  {
    LX_DEBUG_ASSERT (cpu < MAX_CPUS);
    m_words[cpu / BITS_PER_WORD].fetch_and (
        ~(uint64_t{ 1 } << (cpu % BITS_PER_WORD)), order);
  }

  [[nodiscard]] bool
  test_bit (cpu_id_t cpu,
            ktl::memory_order order = ktl::memory_order_acquire) const noexcept
  {
    LX_DEBUG_ASSERT (cpu < MAX_CPUS);
    const uint64_t w = m_words[cpu / BITS_PER_WORD].load (order);
    return (w & (uint64_t{ 1 } << (cpu % BITS_PER_WORD))) != 0;
  }

  [[nodiscard]] bool
  is_empty (ktl::memory_order order = ktl::memory_order_acquire) const noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        if (m_words[i].load (order) != 0)
          {
            return false;
          }
      }
    return true;
  }

  [[nodiscard]] cpu_set
  snapshot (ktl::memory_order order = ktl::memory_order_seq_cst) const noexcept
  {
    cpu_set out;
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        out.m_bits.set_word (i, m_words[i].load (order));
      }
    return out;
  }

private:
  ktl::array<ktl::atomic<uint64_t>, WORD_COUNT> m_words{};
};

#endif // LUME_CPU_SET_H
