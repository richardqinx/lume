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
 * Adapted from Fuchsia Zircon's lib/affine/ratio.h (BSD-style license).
 */
// Floating-point-free 32-bit rational scaling for int64_t values (e.g.
// ticks/ns).

#ifndef AFFINE_RATIO_H
#define AFFINE_RATIO_H

#include <ktl/limits.h>
#include <lume/assert.h>
#include <stdint.h>

namespace affine
{

// Represents an unsigned 32-bit rational factor (numerator / denominator) for
// exact or saturating integer scaling of int64_t values without floating
// point.
class ratio
{
public:
  enum class exact
  {
    NO,
    YES,
  };

  // Rounding behavior for scale ():
  //   val | N | D | DOWN | UP | TOWARDS_ZERO | AWAY_FROM_ZERO
  //   ----+---+---+------+----+--------------+---------------
  //     7 | 1 | 2 |    3 |  4 |            3 |              4
  //    -7 | 1 | 2 |   -4 | -3 |           -3 |             -4
  enum class round
  {
    DOWN,
    UP,
    TOWARDS_ZERO,
    AWAY_FROM_ZERO,
  };

  static constexpr int64_t OVERFLOW_VALUE
      = ktl::numeric_limits<int64_t>::max ();
  static constexpr int64_t UNDERFLOW_VALUE
      = ktl::numeric_limits<int64_t>::min ();

  // Reduces the ratio of N/D
  //
  // Defined only for uint32_t and uint64_t
  template <typename T>
  static void reduce (T *numerator, T *denominator) noexcept;

  // reduce the ratio instance, in-place.
  void
  reduce () noexcept
  {
    reduce (&m_numerator, &m_denominator);
  }

  // Computes (a_num / a_den) * (b_num / b_den). If `exact_mode == exact::YES`,
  // asserts when the reduced result does not fit in 32 bits.
  static void product (uint32_t a_numerator, uint32_t a_denominator,
                       uint32_t b_numerator, uint32_t b_denominator,
                       uint32_t *product_numerator,
                       uint32_t *product_denominator,
                       exact exact_mode = exact::YES) noexcept;

  // Produces the product of a 32 bit ratio and the int64_t as an int64_t.
  // Returns a saturated value (either OVERFLOW_VALUE or UNDERFLOW_VALUE) on
  // overflow/underflow.
  template <round RoundBehavior = round::DOWN>
  [[nodiscard]] static int64_t scale (int64_t value, uint32_t numerator,
                                      uint32_t denominator) noexcept;

  [[nodiscard]] static ratio
  product (ratio a, ratio b, exact exact_mode = exact::YES) noexcept
  {
    uint32_t result_numerator = 0;
    uint32_t result_denominator = 1;
    product (a.numerator (), a.denominator (), b.numerator (),
             b.denominator (), &result_numerator, &result_denominator,
             exact_mode);
    return ratio (result_numerator, result_denominator);
  }

  constexpr ratio () noexcept = default;
  ratio (uint32_t numerator, uint32_t denominator) noexcept
      : m_numerator (numerator), m_denominator (denominator)
  {
    LX_DEBUG_ASSERT (m_denominator != 0);
  }

  [[nodiscard]] constexpr uint32_t
  numerator () const noexcept
  {
    return m_numerator;
  }

  [[nodiscard]] constexpr uint32_t
  denominator () const noexcept
  {
    return m_denominator;
  }

  [[nodiscard]] constexpr bool
  invertible () const noexcept
  {
    return m_numerator != 0;
  }

  [[nodiscard]] ratio
  inverse () const noexcept
  {
    LX_DEBUG_ASSERT (invertible ());
    return ratio{ m_denominator, m_numerator };
  }

  template <round RoundBehavior = round::DOWN>
  [[nodiscard]] int64_t
  scale (int64_t value) const noexcept
  {
    return scale<RoundBehavior> (value, m_numerator, m_denominator);
  }

private:
  uint32_t m_numerator = 1;
  uint32_t m_denominator = 1;
};

[[nodiscard]] inline ratio
operator/ (ratio a, ratio b) noexcept
{
  return ratio::product (a, b.inverse ());
}

[[nodiscard]] inline ratio
operator* (ratio a, ratio b) noexcept
{
  return ratio::product (a, b);
}

[[nodiscard]] inline int64_t
operator* (ratio a, int64_t b) noexcept
{
  return a.scale (b);
}

[[nodiscard]] inline int64_t
operator* (int64_t a, ratio b) noexcept
{
  return b.scale (a);
}

[[nodiscard]] inline int64_t
operator/ (int64_t a, ratio b) noexcept
{
  return b.inverse ().scale (a);
}

} // namespace affine

#endif // AFFINE_RATIO_H
