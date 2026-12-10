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
 * Adapted from Fuchsia Zircon's lib/uart/null.h (BSD-style license).
 */
// Null (bit-bucket) UART driver implementing the UartDriver contract.

#ifndef LIB_UART_NULL_H
#define LIB_UART_NULL_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/concepts.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <lib/uart/uart.h>
#include <stdio.h>

namespace devicetree
{
class property_decoder;
} // namespace devicetree

namespace uart::null
{

struct driver
{
  using config_type = stub_config;

  static constexpr ktl::array<ktl::string_view, 0> DEVICETREE_BINDINGS{};
  static constexpr ktl::string_view CONFIG_NAME = "none";
  static constexpr io_register_type IO_TYPE = io_register_type::NONE;
  static constexpr driver_id DRIVER_ID = driver_id::NONE;

  static ktl::optional<uart::config<driver>>
  try_match (const acpi_lite::acpi_debug_port_descriptor &) noexcept
  {
    return ktl::nullopt;
  }

  static ktl::optional<uart::config<driver>>
  try_match (ktl::string_view str) noexcept
  {
    if (str == CONFIG_NAME)
      {
        return uart::config<driver>{};
      }
    return ktl::nullopt;
  }

  static bool
  try_select (const devicetree::property_decoder &) noexcept
  {
    return false;
  }

  driver () = default;
  explicit driver (const config_type &) noexcept {}

  template <ktl::derived_from<driver> T>
  explicit driver (const uart::config<T> &) noexcept
  {
  }

  [[nodiscard]] constexpr bool
  operator== (const driver &) const noexcept
  {
    return true;
  }

  [[nodiscard]] constexpr bool
  operator!= (const driver &) const noexcept
  {
    return false;
  }

  void
  unparse (FILE *out) const
  {
    fprintf (out, "%.*s", static_cast<int> (CONFIG_NAME.size ()),
             CONFIG_NAME.data ());
  }

  // uart::kernel_driver UartDriver API
  //
  // Each method is a template parameterized by an IoProvider type for
  // accessing the hardware registers so that real driver types can be used
  // with a mock I/O provider in tests independent of actual hardware access.
  // The null driver never uses the `io` arguments.
  template <typename IoProvider>
  void
  init (IoProvider &) noexcept
  {
  }

  template <class IoProvider>
  void
  set_line_control (IoProvider &, ktl::optional<data_bits>,
                    ktl::optional<parity>, ktl::optional<stop_bits>) noexcept
  {
  }

  // return true if write can make forward progress right now.
  template <typename IoProvider>
  [[nodiscard]] bool
  tx_ready (IoProvider &) noexcept
  {
    return true;
  }

  // This is called only when tx_ready() has just returned true. Advance the
  // iterator at least one and as many as is convenient but not past end,
  // outputting each character before advancing.
  template <typename IoProvider, typename It1, typename It2>
  auto
  write (IoProvider &, bool, It1, const It2 &end) noexcept
  {
    return end;
  }

  // Poll for an incoming character and return one if there is one.
  template <typename IoProvider>
  [[nodiscard]] ktl::optional<uint8_t>
  read (IoProvider &) noexcept
  {
    return ktl::nullopt;
  }

  // Enable transmit interrupts so interrupt will be called when tx_ready().
  template <typename IoProvider>
  void
  enable_tx_interrupt (IoProvider &) noexcept
  {
  }

  // Enable receive interrupts so interrupt will be called when rx_ready().
  template <typename IoProvider>
  void
  enable_rx_interrupt (IoProvider &) noexcept
  {
  }

  // Set the uart up to deliver interrupts. This is called after init.
  template <typename IoProvider, typename IrqProvider>
  void
  init_interrupt (IoProvider &, IrqProvider &) noexcept
  {
  }

  template <typename IoProvider, typename Lock, typename Waiter, typename Tx,
            typename Rx>
  void
  interrupt (IoProvider &, Lock &, Waiter &, Tx &&, Rx &&) noexcept
  {
  }

  template <typename IoProvider, typename IrqProvider>
  void
  prepare_for_suspend (IoProvider &, IrqProvider &) noexcept
  {
  }

  template <typename IoProvider, typename IrqProvider>
  void
  wakeup_from_suspend (IoProvider &, IrqProvider &) noexcept
  {
  }

  [[nodiscard]] constexpr config_type
  config () const noexcept
  {
    return {};
  }

  [[nodiscard]] constexpr size_t
  io_slots () const noexcept
  {
    return 0;
  }
};

} // namespace uart::null

#endif // LIB_UART_NULL_H
