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
// Copyright 2023 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_RISCV64_FEATURE_H
#define LIB_ARCH_RISCV64_FEATURE_H

#include <kbl/bit_set.h>
#include <ktl/string_view.h>

namespace arch
{

// An enumeration of RISC-V features.
//
// This is not intended to be exhaustive, but rather to include the features
// that the kernel currently depends on.
//
// Values should not be prescribed manually and are intended to automatically
// increment from 0.
enum class riscv_feature
{
  // Extension for supervisor based timer
  SSTC,

  // SuperVisor extension for Page-Based Memory Types
  SVPBMT,

  // The standard V extension for vector support
  VECTOR,

  // Cache-Block Management Operations
  ZICBOM,

  // Cache-Block Zero Operations
  ZICBOZ,

  // Counter CSRs are accessible
  ZICNTR,

  // Not a real feature, but a bookend that allows us to calculate the largest
  // underlying enum value.
  MAX,

  // No values should appear after MAX.
};

// A simple container abstraction around the set of RISC-V features.
class riscv_features
{
public:
  // Whether a given feature is supported.
  bool
  operator[] (riscv_feature feature) const
  {
    return m_bits.test (static_cast<size_t> (feature));
  }

  riscv_features &
  operator&= (const riscv_features &other)
  {
    m_bits &= other.m_bits;
    return *this;
  }

  // Sets support for a given feature.
  riscv_features &
  set (riscv_feature feature, bool supported = true)
  {
    if (supported)
      {
        m_bits.set (static_cast<size_t> (feature));
      }
    else
      {
        m_bits.clear (static_cast<size_t> (feature));
      }
    return *this;
  }

  // Sets all features referenced in an ISA string.
  riscv_features &set_many (ktl::string_view isa_string);

private:
  kbl::bit_set<static_cast<size_t> (riscv_feature::MAX)> m_bits;
};

} // namespace arch

#endif // LIB_ARCH_RISCV64_FEATURE_H
