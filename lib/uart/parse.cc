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
 * Adapted from Fuchsia Zircon's lib/uart/parse.cc (BSD-style license).
 */
// UART configuration string parsing and unparsing specializations.

#include "parse.h"

#include <lib/uart/uart.h>

namespace uart
{

using internal::parse_ints;
using internal::unparse_ints;

template <>
ktl::optional<mmio_config>
parse_config<mmio_config> (ktl::string_view str)
{
  mmio_config cfg{};
  if (parse_ints (str, &cfg.mmio_phys, &cfg.irq, &cfg.flags) > 1)
    {
      return cfg;
    }
  return ktl::nullopt;
}

template <>
void
unparse_config (const mmio_config &cfg, FILE *out)
{
  unparse_ints (out, cfg.mmio_phys, cfg.irq, cfg.flags);
}

template <>
ktl::optional<pio_config>
parse_config<pio_config> (ktl::string_view str)
{
  pio_config cfg{};
  if (parse_ints (str, &cfg.base, &cfg.irq) == 2)
    {
      return cfg;
    }
  return ktl::nullopt;
}

template <>
void
unparse_config (const pio_config &cfg, FILE *out)
{
  unparse_ints (out, cfg.base, cfg.irq);
}

} // namespace uart
