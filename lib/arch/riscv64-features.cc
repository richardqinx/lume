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

#include <lib/arch/riscv64/feature.h>
#include <lume/assert.h>

#include <ktl/utility.h>

namespace arch
{

riscv_features &
riscv_features::set_many (ktl::string_view isa_string)
{

  auto next_token = [&isa_string] () -> ktl::string_view
    {
      size_t pos = isa_string.find ('_');
      if (pos == ktl::string_view::npos)
        { // Last token.
          return ktl::exchange (isa_string, {});
        }
      ktl::string_view token = isa_string.substr (0, pos);
      isa_string.remove_prefix (pos + 1);
      return token;
    };

  ktl::string_view standard_exts = next_token ();
  LX_ASSERT (standard_exts.starts_with ("rv32")
             || standard_exts.starts_with ("rv64"));
  standard_exts.remove_prefix (4); // Eat "rv{32,64}".
  if (standard_exts.find ('v') != ktl::string_view::npos)
    {
      set (riscv_feature::VECTOR);
    }

  while (!isa_string.empty ())
    {
      ktl::string_view ext = next_token ();
      if (ext == "sstc"sv)
        {
          set (riscv_feature::SSTC);
        }
      else if (ext == "svpbmt"sv)
        {
          set (riscv_feature::SVPBMT);
        }
      else if (ext == "zicbom"sv)
        {
          set (riscv_feature::ZICBOM);
        }
      else if (ext == "zicboz"sv)
        {
          set (riscv_feature::ZICBOZ);
        }
      else if (ext == "zicntr"sv)
        {
          set (riscv_feature::ZICNTR);
        }
    }
  return *this;
}

} // namespace arch
