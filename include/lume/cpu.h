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
// Architecture-independent CPU topology registry and feature-set abstraction.

#ifndef LUME_CPU_H
#define LUME_CPU_H

#include <kbl/bit_set.h>
#include <kbl/result.h>
#include <ktl/type_traits.h>
#include <linux/types.h>
#include <lume/assert.h>

#ifndef LUME_MAX_CPUS
#ifdef CONFIG_NR_CPUS
#define LUME_MAX_CPUS CONFIG_NR_CPUS
#else
#define LUME_MAX_CPUS 64
#endif
#endif

using cpu_id_t = u32;
using cpu_mask = kbl::bit_set<LUME_MAX_CPUS>;

inline constexpr cpu_id_t CPU_ID_INVALID = ~cpu_id_t{0};

enum class cpu_state : u8
{
  OFFLINE = 0,
  PRESENT,
  ONLINE,
};

struct cpu_info
{
  cpu_id_t logical_id = CPU_ID_INVALID;
  u64 hardware_id = 0;
  cpu_state state = cpu_state::OFFLINE;
  bool is_boot_cpu = false;
};

// Architecture-neutral CPU feature bitmap parameterized by an architecture's
// scoped enum whose final enumerator is `MAX`.
template <typename FeatureEnum>
class cpu_feature_set
{
  static_assert (ktl::is_enum_v<FeatureEnum>,
                 "cpu_feature_set requires an enum type");

  static constexpr size_t FEATURE_COUNT
      = static_cast<size_t> (FeatureEnum::MAX);

public:
  constexpr cpu_feature_set () noexcept = default;

  [[nodiscard]] static constexpr size_t
  size () noexcept
  {
    return FEATURE_COUNT;
  }

  [[nodiscard]] constexpr bool
  has (FeatureEnum feature) const noexcept
  {
    const size_t idx = static_cast<size_t> (feature);
    LX_DEBUG_ASSERT (idx < FEATURE_COUNT);
    return m_bits.test (idx);
  }

  [[nodiscard]] constexpr bool
  operator[] (FeatureEnum feature) const noexcept
  {
    return has (feature);
  }

  constexpr cpu_feature_set &
  set (FeatureEnum feature, bool supported = true) noexcept
  {
    const size_t idx = static_cast<size_t> (feature);
    LX_DEBUG_ASSERT (idx < FEATURE_COUNT);
    if (supported)
      {
        m_bits.set (idx);
      }
    else
      {
        m_bits.clear (idx);
      }
    return *this;
  }

  constexpr cpu_feature_set &
  clear (FeatureEnum feature) noexcept
  {
    return set (feature, false);
  }

  constexpr void
  reset () noexcept
  {
    m_bits.reset ();
  }

  [[nodiscard]] constexpr bool
  any () const noexcept
  {
    return m_bits.any ();
  }

  [[nodiscard]] constexpr bool
  none () const noexcept
  {
    return m_bits.none ();
  }

  [[nodiscard]] constexpr size_t
  count () const noexcept
  {
    return m_bits.count ();
  }

  constexpr cpu_feature_set &
  operator&= (const cpu_feature_set &other) noexcept
  {
    m_bits &= other.m_bits;
    return *this;
  }

  constexpr cpu_feature_set &
  operator|= (const cpu_feature_set &other) noexcept
  {
    m_bits |= other.m_bits;
    return *this;
  }

  [[nodiscard]] friend constexpr cpu_feature_set
  operator& (cpu_feature_set lhs, const cpu_feature_set &rhs) noexcept
  {
    lhs &= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr cpu_feature_set
  operator| (cpu_feature_set lhs, const cpu_feature_set &rhs) noexcept
  {
    lhs |= rhs;
    return lhs;
  }

  [[nodiscard]] friend constexpr bool
  operator== (const cpu_feature_set &lhs, const cpu_feature_set &rhs) noexcept
  {
    return lhs.m_bits == rhs.m_bits;
  }

private:
  kbl::bit_set<FEATURE_COUNT> m_bits;
};

// CPU topology registry (static storage, zero heap allocation).
//
// Boot CPU (is_boot_cpu == true) is always assigned logical_id 0; secondary
// CPUs are assigned consecutive logical IDs starting from 1.
kbl::result<cpu_id_t, int> cpu_register (u64 hardware_id, bool is_boot_cpu);
kbl::result<void, int> cpu_mark_online (cpu_id_t logical_id);

[[nodiscard]] const cpu_info *cpu_get (cpu_id_t logical_id);
[[nodiscard]] const cpu_info *cpu_from_hardware_id (u64 hardware_id);

[[nodiscard]] size_t cpu_present_count ();
[[nodiscard]] size_t cpu_online_count ();
[[nodiscard]] const cpu_mask &cpu_present_mask ();
[[nodiscard]] const cpu_mask &cpu_online_mask ();

// Reset registry state (intended for early re-init or host unit tests).
void cpu_registry_reset ();

#endif // LUME_CPU_H
