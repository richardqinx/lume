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
// Copyright 2025 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_RISCV64_TARGET_PAGING_TRAITS_H
#define LIB_ARCH_RISCV64_TARGET_PAGING_TRAITS_H

#include <lib/arch/riscv64/paging-traits.h>

#include <ktl/string_view.h>

//
// This header gives a uniform arch-agnostic spelling to the definitions in
// <lib/arch/riscv64/paging-traits.h>.
//

namespace arch
{

using paging_configuration = riscv_satp::mode_type;

constexpr paging_configuration
paging_configuration_from_string (ktl::string_view name)
{
  return riscv_satp_mode_from_string (name);
}

template <paging_configuration Config>
using lower_paging_traits = riscv_paging_traits<Config>;

template <paging_configuration Config>
using upper_paging_traits = lower_paging_traits<Config>;

} // namespace arch

#endif // LIB_ARCH_RISCV64_TARGET_PAGING_TRAITS_H
