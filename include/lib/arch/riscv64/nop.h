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

#ifndef LIB_ARCH_RISCV64_NOP_H
#define LIB_ARCH_RISCV64_NOP_H

#include <ktl/array.h>
#include <stdint.h>
#include <ktl/span.h>

namespace arch
{

// Encodes information on the riscv64 `nop` instruction.
// See <lib/arch/nop.h> for expectations for
// the static members of this struct.
struct riscv_nop_traits
{
  static constexpr uint16_t CNOP[] = { 0x01 };
  static constexpr uint16_t NOP[] = { 0x13, 0 };

  static constexpr ktl::array<ktl::span<const uint16_t>, 2> NOP_PATTERNS = {
    ktl::span{ NOP },
    ktl::span{ CNOP },
  };
};

} // namespace arch

#endif // LIB_ARCH_RISCV64_NOP_H
