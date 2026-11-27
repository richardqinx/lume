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
// Minimal Itanium C++ ABI runtime glue for freestanding C++23 kernel code.
//
// Notes:
// - Global static constructors (.init_array) are forbidden in Lume.
// - `-fno-use-cxa-atexit` and `-fno-threadsafe-statics` are enabled in Kbuild,
//   so `__cxa_atexit` and `__cxa_guard_*` are not required.
// - Heap-backed `operator delete` overloads will live under `mm/` once the
//   kernel heap allocator is introduced.

#include <lume/assert.h>

extern "C" [[noreturn]] void __cxa_pure_virtual ();
extern "C" [[noreturn]] void __cxa_deleted_virtual ();

extern "C" [[noreturn]] void
__cxa_pure_virtual ()
{
  LX_PANIC ("pure virtual function called");
}

extern "C" [[noreturn]] void
__cxa_deleted_virtual ()
{
  LX_PANIC ("deleted virtual function called");
}
