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
// Copyright 2021 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#include <lib/arch/intrin.h>
#include <lib/arch/random.h>
#include <lib/arch/x86/boot-cpuid.h>

namespace arch
{
namespace
{

template <bool Reseed>
ktl::optional<uint64_t>
use_intrinsic ()
{
  return ktl::nullopt;
}

// The `rdrand` and `rdseed` instructions might fail if the system is under
// heavy load. Intel recommends wrapping them in a limited retry-loop to
// increase the chance of success.
//
// [intel/drng] 5.2.1 Retry Recommendations
// For rdrand, a failure after 10 retries would indicate a CPU issue.
//
// [intel/drng] 5.3.1 Retry Recommendations
// For rdseed, the guideline is to retry with calls to "pause" in between, and
// give up after a short number of retries.
// It is common for rdseed to fail if it is being called faster than it can
// generate values. There are no guarantees that it will ever succeed.
template <bool Reseed> constexpr int RETRIES = Reseed ? 200 : 10;

#ifdef __x86_64__
template <>
[[gnu::target ("rdrnd")]] ktl::optional<uint64_t>
use_intrinsic<false> ()
{
  unsigned long long int value;
  return _rdrand64_step (&value) ? ktl::make_optional (value) : ktl::nullopt;
}

template <>
[[gnu::target ("rdseed")]] ktl::optional<uint64_t>
use_intrinsic<true> ()
{
  unsigned long long int value;
  return _rdseed64_step (&value) ? ktl::make_optional (value) : ktl::nullopt;
}

#endif // __x86_64__

} // namespace

template <bool Reseed>
bool
random<Reseed>::supported ()
{
#ifdef __x86_64__
  if constexpr (Reseed)
    {
      return boot_cpuid<cpuid_extended_feature_flags_b> ().rdseed ();
    }
  else
    {
      return boot_cpuid<cpuid_feature_flags_c> ().rdrand ();
    }
#endif
  return false;
}

template <bool Reseed>
ktl::optional<uint64_t>
random<Reseed>::get (ktl::optional<unsigned int> retries)
{
  unsigned int i = retries.value_or (RETRIES<Reseed>);
  do
    {
      if (auto result = use_intrinsic<Reseed> (); result.has_value ())
        {
          return result;
        }
      if constexpr (Reseed)
        {
          arch::yield ();
        }
    }
  while (i-- > 0);
  return ktl::nullopt;
}

template struct random<false>;
template struct random<true>;

} // namespace arch
