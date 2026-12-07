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
// Copyright 2022 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef LIB_ARCH_HWREG_H
#define LIB_ARCH_HWREG_H

#include <lib/hwreg/bitfields.h>

namespace arch
{

// Various hwreg types declared in <lib/arch/...> headers use the template
// argument arch::enable_printer in place of hwreg::enable_printer.  The hwreg
// printing support has an unreasonable runtime cost for the non-printing uses.
// In particular, it makes the hwreg objects very large and need runtime
// construction, as oppoosed to being tiny one-word objects whose construction
// is inlined away.  This adds setup overhead to code using the types, but more
// importantly makes functions using several such objects get unreasonable
// stack sizes very quickly.  So it's conditionally compiled in only in places
// that want that support, which is generally only useful in build-time and
// test code and isn't used in production code where keeping the hwreg types
// optimal is important.  Hence, this should not be enabled when compiling code
// for the kernel or any such place, but only in test-only code.

#ifdef LIB_ARCH_PRINTERS
using enable_printer = hwreg::enable_printer;
#else
using enable_printer = void;
#endif

} // namespace arch

#endif // LIB_ARCH_HWREG_H
