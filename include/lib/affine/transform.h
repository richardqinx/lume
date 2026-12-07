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
 * Adapted from Fuchsia Zircon's lib/affine/transform.h (BSD-style license).
 */
// 1-D integer affine transformation between signed 64-bit timelines.

#ifndef AFFINE_TRANSFORM_H
#define AFFINE_TRANSFORM_H

#include <lib/affine/ratio.h>
#include <lib/affine/utils.h>
#include <lume/assert.h>
#include <stdint.h>

namespace affine
{

// Represents a 1-D affine transformation from signed 64-bit space A to B:
//   f(a) = (((a - a_offset) * ratio.numerator) / ratio.denominator) + b_offset
//
// Each stage saturates independently by default (saturate::YES).
class transform
{
public:
  using exact = ratio::exact;
  enum class saturate
  {
    NO,
    YES,
  };

  template <saturate SaturateMode = saturate::YES>
  [[nodiscard]] static int64_t
  apply (int64_t a_offset, int64_t b_offset, ratio r, int64_t val) noexcept
  {
    if constexpr (SaturateMode == saturate::YES)
      {
        return utils::clamp_add (r.scale (utils::clamp_sub (val, a_offset)),
                                 b_offset);
      }
    else
      {
        return ((val - a_offset) * r) + b_offset;
      }
  }

  template <saturate SaturateMode = saturate::YES>
  [[nodiscard]] static int64_t
  apply_inverse (int64_t a_offset, int64_t b_offset, ratio r,
                 int64_t val) noexcept
  {
    return apply<SaturateMode> (b_offset, a_offset, r.inverse (), val);
  }

  // Default construction is the identity transform.
  constexpr transform () noexcept = default;

  constexpr transform (int64_t a_offset, int64_t b_offset, ratio r) noexcept
      : m_a_offset (a_offset), m_b_offset (b_offset), m_ratio (r)
  {
  }

  constexpr explicit transform (ratio r) noexcept : m_ratio (r) {}

  [[nodiscard]] constexpr bool
  invertible () const noexcept
  {
    return m_ratio.invertible ();
  }

  [[nodiscard]] constexpr int64_t
  a_offset () const noexcept
  {
    return m_a_offset;
  }

  [[nodiscard]] constexpr int64_t
  b_offset () const noexcept
  {
    return m_b_offset;
  }

  [[nodiscard]] constexpr ratio
  get_ratio () const noexcept
  {
    return m_ratio;
  }

  [[nodiscard]] constexpr uint32_t
  numerator () const noexcept
  {
    return m_ratio.numerator ();
  }

  [[nodiscard]] constexpr uint32_t
  denominator () const noexcept
  {
    return m_ratio.denominator ();
  }

  [[nodiscard]] transform
  inverse () const noexcept
  {
    return transform (m_b_offset, m_a_offset, m_ratio.inverse ());
  }

  template <saturate SaturateMode = saturate::YES>
  [[nodiscard]] int64_t
  apply (int64_t val) const noexcept
  {
    return apply<SaturateMode> (m_a_offset, m_b_offset, m_ratio, val);
  }

  template <saturate SaturateMode = saturate::YES>
  [[nodiscard]] int64_t
  apply_inverse (int64_t subject_input) const noexcept
  {
    LX_DEBUG_ASSERT (m_ratio.denominator () != 0);
    return apply_inverse<SaturateMode> (m_a_offset, m_b_offset, m_ratio,
                                        subject_input);
  }

  template <saturate SaturateMode = saturate::YES>
  [[nodiscard]] int64_t
  operator() (int64_t val) const noexcept
  {
    return apply<SaturateMode> (val);
  }

  // Composes B->C and A->B producing A->C.
  [[nodiscard]] static transform
  compose (const transform &bc, const transform &ab,
           exact exact_mode = exact::YES) noexcept;

private:
  int64_t m_a_offset = 0;
  int64_t m_b_offset = 0;
  ratio m_ratio{};
};

[[nodiscard]] inline transform
operator* (const transform &bc, const transform &ab) noexcept
{
  return transform::compose (bc, ab);
}

} // namespace affine

#endif // AFFINE_TRANSFORM_H
