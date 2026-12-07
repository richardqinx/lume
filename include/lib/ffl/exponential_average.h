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
 * Adapted from Fuchsia Zircon's ffl/exponential_average.h (BSD-style license).
 */
// Single-rate and dual-rate fixed-point exponential moving average + variance.

#ifndef FFL_EXPONENTIAL_AVERAGE_H
#define FFL_EXPONENTIAL_AVERAGE_H

#include <lib/ffl/fixed.h>
#include <lume/assert.h>
#include <stddef.h>

namespace ffl
{

// Tracks an exponential moving average (single-rate with `alpha`, or dual-rate
// with `alpha` for downward deltas and `beta` for upward deltas) and its
// variance, with smoothing factors in [0, 1].
template <typename Value, typename Alpha, typename Beta>
class exponential_average;

template <typename V, size_t VFractionalBits, typename A,
          size_t AFractionalBits, typename B, size_t BFractionalBits>
class exponential_average<fixed<V, VFractionalBits>, fixed<A, AFractionalBits>,
                          fixed<B, BFractionalBits>>
{
public:
  using value_type = fixed<V, VFractionalBits>;
  using alpha_type = fixed<A, AFractionalBits>;
  using beta_type = fixed<B, BFractionalBits>;

  constexpr exponential_average (value_type value, alpha_type alpha) noexcept
      : exponential_average (value, alpha, alpha)
  {
  }

  constexpr exponential_average (value_type value, alpha_type alpha,
                                 beta_type beta) noexcept
      : m_average (value), m_alpha (alpha), m_beta (beta)
  {
    LX_ASSERT (alpha >= 0 && alpha <= 1);
    LX_ASSERT (beta >= 0 && beta <= 1);
  }

  constexpr void
  add_sample (value_type sample) noexcept
  {
    const value_type delta = sample - m_average;
    if (delta >= 0)
      {
        m_average += value_type{ m_beta * delta };
        m_variance = (beta_type (1) - m_beta)
                     * (m_variance + (m_beta * delta) * delta);
      }
    else
      {
        m_average += value_type{ m_alpha * delta };
        m_variance = (alpha_type (1) - m_alpha)
                     * (m_variance + (m_alpha * delta) * delta);
      }
  }

  [[nodiscard]] constexpr value_type
  value () const noexcept
  {
    return m_average;
  }

  [[nodiscard]] constexpr value_type
  variance () const noexcept
  {
    return m_variance;
  }

private:
  value_type m_average;
  value_type m_variance = value_type{ 0 };
  const alpha_type m_alpha;
  const beta_type m_beta;
};

template <typename V, size_t VFractionalBits, typename A,
          size_t AFractionalBits>
exponential_average (fixed<V, VFractionalBits>, fixed<A, AFractionalBits>)
    -> exponential_average<fixed<V, VFractionalBits>,
                           fixed<A, AFractionalBits>,
                           fixed<A, AFractionalBits>>;

template <typename V, size_t VFractionalBits, typename A,
          size_t AFractionalBits, typename B, size_t BFractionalBits>
exponential_average (fixed<V, VFractionalBits>, fixed<A, AFractionalBits>,
                     fixed<B, BFractionalBits>)
    -> exponential_average<fixed<V, VFractionalBits>,
                           fixed<A, AFractionalBits>,
                           fixed<B, BFractionalBits>>;

} // namespace ffl

#endif // FFL_EXPONENTIAL_AVERAGE_H
