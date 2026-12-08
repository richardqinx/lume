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
// Fixed-size, allocation-free bitset for CPU feature sets, masks, and IDs.

#ifndef KBL_BIT_SET_H
#define KBL_BIT_SET_H

#include <kbl/align.h>
#include <ktl/array.h>
#include <ktl/bit.h>
#include <ktl/optional.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace kbl
{

template <size_t N> class bit_set
{
  static_assert (N > 0, "kbl::bit_set<N> requires N > 0");

  static constexpr size_t BITS_PER_WORD = 64;
  static constexpr size_t WORD_COUNT = div_round_up (N, BITS_PER_WORD);
  static constexpr size_t TAIL_BITS = N % BITS_PER_WORD;
  static constexpr uint64_t LAST_WORD_MASK
      = TAIL_BITS == 0 ? ~uint64_t{ 0 } : ((uint64_t{ 1 } << TAIL_BITS) - 1);

public:
  constexpr bit_set () noexcept = default;

  [[nodiscard]] static constexpr size_t
  size () noexcept
  {
    return N;
  }

  [[nodiscard]] static constexpr size_t
  word_count () noexcept
  {
    return WORD_COUNT;
  }

  [[nodiscard]] constexpr uint64_t
  word (size_t idx) const noexcept
  {
    LX_DEBUG_ASSERT (idx < WORD_COUNT);
    return m_words[idx];
  }

  constexpr void
  set_word (size_t idx, uint64_t val) noexcept
  {
    LX_DEBUG_ASSERT (idx < WORD_COUNT);
    if (idx + 1 == WORD_COUNT)
      {
        val &= LAST_WORD_MASK;
      }
    m_words[idx] = val;
  }

  constexpr void
  set (size_t bit) noexcept
  {
    LX_DEBUG_ASSERT (bit < N);
    m_words[word_index (bit)] |= bit_mask (bit);
  }

  constexpr void
  clear (size_t bit) noexcept
  {
    LX_DEBUG_ASSERT (bit < N);
    m_words[word_index (bit)] &= ~bit_mask (bit);
  }

  constexpr void
  flip (size_t bit) noexcept
  {
    LX_DEBUG_ASSERT (bit < N);
    m_words[word_index (bit)] ^= bit_mask (bit);
  }

  constexpr void
  reset () noexcept
  {
    m_words.fill (0);
  }

  constexpr void
  set_all () noexcept
  {
    m_words.fill (~uint64_t{ 0 });
    m_words[WORD_COUNT - 1] &= LAST_WORD_MASK;
  }

  [[nodiscard]] constexpr bool
  test (size_t bit) const noexcept
  {
    LX_DEBUG_ASSERT (bit < N);
    return (m_words[word_index (bit)] & bit_mask (bit)) != 0;
  }

  [[nodiscard]] constexpr bool
  any () const noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        if (m_words[i] != 0)
          {
            return true;
          }
      }
    return false;
  }

  [[nodiscard]] constexpr bool
  none () const noexcept
  {
    return !any ();
  }

  [[nodiscard]] constexpr bool
  all () const noexcept
  {
    for (size_t i = 0; i + 1 < WORD_COUNT; ++i)
      {
        if (m_words[i] != ~uint64_t{ 0 })
          {
            return false;
          }
      }
    return m_words[WORD_COUNT - 1] == LAST_WORD_MASK;
  }

  [[nodiscard]] constexpr size_t
  count () const noexcept
  {
    size_t total = 0;
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        total += static_cast<size_t> (ktl::popcount (m_words[i]));
      }
    return total;
  }

  [[nodiscard]] constexpr ktl::optional<size_t>
  find_first_set () const noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        if (m_words[i] != 0)
          {
            return i * BITS_PER_WORD
                   + static_cast<size_t> (ktl::countr_zero (m_words[i]));
          }
      }
    return ktl::nullopt;
  }

  [[nodiscard]] constexpr ktl::optional<size_t>
  find_first_zero () const noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        const uint64_t mask
            = (i + 1 == WORD_COUNT) ? LAST_WORD_MASK : ~uint64_t{ 0 };
        const uint64_t inverted = (~m_words[i]) & mask;
        if (inverted != 0)
          {
            return i * BITS_PER_WORD
                   + static_cast<size_t> (ktl::countr_zero (inverted));
          }
      }
    return ktl::nullopt;
  }

  constexpr bit_set &
  operator&= (const bit_set &rhs) noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        m_words[i] &= rhs.m_words[i];
      }
    return *this;
  }

  constexpr bit_set &
  operator|= (const bit_set &rhs) noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        m_words[i] |= rhs.m_words[i];
      }
    return *this;
  }

  constexpr bit_set &
  operator^= (const bit_set &rhs) noexcept
  {
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        m_words[i] ^= rhs.m_words[i];
      }
    return *this;
  }

  [[nodiscard]] constexpr bit_set
  operator~() const noexcept
  {
    bit_set out;
    for (size_t i = 0; i < WORD_COUNT; ++i)
      {
        out.m_words[i] = ~m_words[i];
      }
    out.m_words[WORD_COUNT - 1] &= LAST_WORD_MASK;
    return out;
  }

  [[nodiscard]] friend constexpr bit_set
  operator& (bit_set lhs, const bit_set &rhs) noexcept
  {
    lhs &= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr bit_set
  operator| (bit_set lhs, const bit_set &rhs) noexcept
  {
    lhs |= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr bit_set
  operator^ (bit_set lhs, const bit_set &rhs) noexcept
  {
    lhs ^= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr bool
  operator== (const bit_set &lhs, const bit_set &rhs) noexcept
  {
    return lhs.m_words == rhs.m_words;
  }

private:
  static constexpr size_t
  word_index (size_t bit) noexcept
  {
    return bit / BITS_PER_WORD;
  }

  static constexpr uint64_t
  bit_mask (size_t bit) noexcept
  {
    return uint64_t{ 1 } << (bit % BITS_PER_WORD);
  }

  ktl::array<uint64_t, WORD_COUNT> m_words{};
};

} // namespace kbl

#endif // KBL_BIT_SET_H
