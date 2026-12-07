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

#ifndef LIB_ARCH_RANDOM_H
#define LIB_ARCH_RANDOM_H

#include <stdint.h>
#include <ktl/optional.h>

namespace arch
{

// There are two flavors of CPU random number generation:
//  1. reseeded occasionally as the hardware chooses
//  2. reseeded immediately on request
// The second offers stronger randomness guarantees when it's available,
// but may deplete the available random state more quickly than the first.
template <bool Reseed> struct random
{
  // Returns true if the hardware supports the operation.
  // If this returns false, it's not safe to call get()!
  [[gnu::const]] static bool supported ();

  // Fetch a random value if it can be gotten quickly.  If the hardware doesn't
  // succeed on the first try, This does a recommended standard number of
  // retries by default (argument is ktl::nullopt), or the exact number passed.
  // Returns ktl::nullopt if no value is immediately available.  Simply looping
  // will eventually make one available, but on a CPU not stressed with other
  // uses of the RNG hardware the standard retries should suffice so this
  // failing should be considered unusual.
  static ktl::optional<uint64_t> get (ktl::optional<unsigned int> retries
                                      = ktl::nullopt);
};

extern template struct random<false>;
extern template struct random<true>;

} // namespace arch

#endif // LIB_ARCH_RANDOM_H
