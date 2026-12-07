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
// Copyright 2020 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#include <lib/arch/x86/boot-cpuid.h>
#include <lume/special_sections.h>

namespace arch::internal
{

// The zeroth basic, hypervisor, and extended leaves (0, 0x4000'0000, and
// 0x8000'0000) are handled specially in initialize_boot_cpuid itself.
// Note that they are not described in the special section.
cpuid_io g_boot_cpuid0;
cpuid_io g_boot_cpuid_hyp0;
cpuid_io g_boot_cpuid_ext0;

// These are defined with assembly-friendly names, but have standard metadata
// to get them initialized by initialize_boot_cpuid only if they're linked in.
cpuid_io g_boot_cpuid_feature;
cpuid_io g_boot_cpuid_extf;

} // namespace arch::internal
