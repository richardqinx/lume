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
 * Adapted from Fuchsia Zircon's lib/uart/qemu.h (BSD-style license).
 */
// Hard-coded QEMU UART configurations per architecture.

#ifndef LIB_UART_QEMU_H
#define LIB_UART_QEMU_H

#include <lib/uart/ns8250.h>
#include <lib/uart/null.h>
#include <lib/uart/pl011.h>
#include <lib/uart/uart.h>

namespace uart::qemu
{

#if defined(__aarch64__)

inline constexpr uart::config<pl011::driver> CONFIG{ pl011::QEMU_CONFIG };

#elif defined(__x86_64__) || defined(__i386__)

inline constexpr uart::config<ns8250::pio_driver> CONFIG{
  ns8250::LEGACY_CONFIG
};

#elif defined(__riscv)

inline constexpr uart::config<ns8250::mmio8_driver> CONFIG{ {
    .mmio_phys = 0x10000000,
    .irq = 10,
} };

#else

inline constexpr uart::config<null::driver> CONFIG{};

#endif

} // namespace uart::qemu

#endif // LIB_UART_QEMU_H
