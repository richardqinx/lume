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

#ifndef LIB_ARCH_RISCV64_TARGET_INTERNAL_ARCH_BACKTRACE_H
#define LIB_ARCH_RISCV64_TARGET_INTERNAL_ARCH_BACKTRACE_H

#include <stddef.h>

namespace arch::internal
{

// Frame pointers point to the CFA (the SP on entry); the FP, PC pair is always
// just below the CFA on the stack.
inline constexpr ptrdiff_t ARCH_FP_OFFSET = -1;

} // namespace arch::internal

#endif // LIB_ARCH_RISCV64_TARGET_INTERNAL_ARCH_BACKTRACE_H
