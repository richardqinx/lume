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

#include <stdint.h>

#include <ktl/atomic.h>
#include <libc/stdlib.h>

namespace
{

constexpr uint64_t prng_multiplier = 6364136223846793005ULL;
constexpr uint64_t prng_increment = 1;
constexpr int rand_shift = 33;

uint64_t
next_prng (uint64_t state)
{
  return prng_multiplier * state + prng_increment;
}

int
prng_result (uint64_t state)
{
  return static_cast<int> (state >> rand_shift);
}

constinit ktl::atomic<uint64_t> prng_state{ 0 };

} // namespace

extern "C" void
srand (unsigned int seed)
{
  prng_state.store (static_cast<uint64_t> (seed) - 1,
                    ktl::memory_order_relaxed);
}

extern "C" int
rand_r (uint64_t *seed)
{
  *seed = next_prng (*seed);
  return prng_result (*seed);
}

extern "C" int
rand ()
{
  uint64_t old_state = prng_state.load (ktl::memory_order_relaxed);
  uint64_t new_state;

  do
    {
      new_state = next_prng (old_state);
    }
  while (!prng_state.compare_exchange_weak (old_state, new_state,
                                            ktl::memory_order_relaxed));

  return prng_result (new_state);
}
