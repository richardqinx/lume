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
 * Adapted from Fuchsia Zircon's lib/uart/pl011.h (BSD-style license).
 */
// ARM PrimeCell PL011 UART driver.

#ifndef LIB_UART_PL011_H
#define LIB_UART_PL011_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <ktl/utility.h>
#include <lib/hwreg/bitfields.h>
#include <lib/uart/interrupt.h>
#include <lib/uart/uart.h>

namespace uart::pl011
{

inline constexpr mmio_config QEMU_CONFIG{
  .mmio_phys = 0x09000000,
  .irq = 33,
  .flags = static_cast<uint32_t> (irq_flags::LEVEL_TRIGGERED
                                  | irq_flags::POLARITY_HIGH),
};

// We use expanded title (first clause in the Function column of the manual)
// rather than the acronym (Name column in the manual) for readability, except
// for the RS-232 standard acronyms and tx/rx for transmit/receive.
struct data_register : public hwreg::register_base<data_register, uint16_t>
{
  // 15:12 reserved.
  DEF_BIT (11, overrun_error);
  DEF_BIT (10, break_error);
  DEF_BIT (9, parity_error);
  DEF_BIT (8, framing_error);
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<data_register> (0);
  }
};

struct flag_register : public hwreg::register_base<flag_register, uint16_t>
{
  // 15:9 reserved, do not modify.
  DEF_BIT (8, ri);
  DEF_BIT (7, tx_fifo_empty);
  DEF_BIT (6, rx_fifo_full);
  DEF_BIT (5, tx_fifo_full);
  DEF_BIT (4, rx_fifo_empty);
  DEF_BIT (3, busy);
  DEF_BIT (2, dcd);
  DEF_BIT (1, dsr);
  DEF_BIT (0, cts);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<flag_register> (0x18);
  }
};

struct control_register
    : public hwreg::register_base<control_register, uint16_t>
{
  DEF_BIT (15, cts_enable);
  DEF_BIT (14, rts_enable);
  DEF_BIT (13, out2);
  DEF_BIT (12, out1);
  DEF_BIT (11, rts);
  DEF_BIT (10, dtr);
  DEF_BIT (9, rx_enable);
  DEF_BIT (8, tx_enable);
  DEF_BIT (7, loopback_enable);
  // 6:3 reserved, do not modify.
  DEF_BIT (2, sir_low_power);
  DEF_BIT (1, sir_enable);
  DEF_BIT (0, uart_enable);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<control_register> (0x30);
  }
};

struct interrupt_fifo_level_select_register
    : public hwreg::register_base<interrupt_fifo_level_select_register,
                                  uint16_t>
{
  // 15:6 reserved, do not modify.
  enum class level : uint8_t
  {
    ONE_EIGHTH = 0b000,
    ONE_QUARTER = 0b001,
    ONE_HALF = 0b010,
    THREE_QUARTERS = 0b011,
    SEVEN_EIGHTHS = 0b100,
  };

  DEF_ENUM_FIELD (level, 5, 3, rx);
  DEF_ENUM_FIELD (level, 2, 0, tx);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<interrupt_fifo_level_select_register> (0x34);
  }
};

// The three interrupt-related registers have the same fields. Neither
// inheritance nor template tricks seem to work with hwreg types, so rather
// than repeating the same fields in three types, just use one type with three
// different get functions.
struct interrupt_register
    : public hwreg::register_base<interrupt_register, uint16_t>
{
  // 15:11 reserved, do not modify.
  DEF_BIT (10, overrun_error);
  DEF_BIT (9, break_error);
  DEF_BIT (8, parity_error);
  DEF_BIT (7, framing_error);
  DEF_BIT (6, rx_timeout);
  DEF_BIT (5, tx);
  DEF_BIT (4, rx);
  DEF_BIT (3, dsr);
  DEF_BIT (2, dcd);
  DEF_BIT (1, cts);
  DEF_BIT (0, ri);

  static auto
  get (uint32_t offset) noexcept
  {
    return hwreg::register_addr<interrupt_register> (offset);
  }
};

struct interrupt_mask_set_clear_register
{
  static auto
  get () noexcept
  {
    return interrupt_register::get (0x38);
  }
};

struct interrupt_masked_status_register
{
  static auto
  get () noexcept
  {
    return interrupt_register::get (0x40);
  }
};

struct interrupt_clear_register
{
  static auto
  get () noexcept
  {
    return interrupt_register::get (0x44);
  }
};

struct line_control_register
    : public hwreg::register_base<line_control_register, uint16_t>
{
  DEF_FIELD (15, 8, reserved);
  DEF_BIT (7, enable_sticky_parity);
  DEF_FIELD (6, 5, word_length);
  DEF_BIT (4, fifo_enable);
  DEF_BIT (3, enable_two_stop_bits);
  DEF_BIT (2, enable_even_parity);
  DEF_BIT (1, enable_parity);
  DEF_BIT (0, enable_send_break);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<line_control_register> (0x2c);
  }
};

inline constexpr size_t IO_SLOTS = 0x44 + sizeof (uint16_t);

struct driver : public driver_base<driver, driver_id::PL011, mmio_config,
                                   io_register_type::MMIO8, IO_SLOTS>
{
  using base = driver_base<driver, driver_id::PL011, mmio_config,
                           io_register_type::MMIO8, IO_SLOTS>;

  static constexpr ktl::array<ktl::string_view, 2> DEVICETREE_BINDINGS{
    "arm,primecell",
    "arm,pl011",
  };
  static constexpr ktl::string_view CONFIG_NAME = "pl011";

  template <typename... Args>
  explicit driver (Args &&...args) noexcept
      : base (ktl::forward<Args> (args)...)
  {
  }

  using base::try_match;

  static ktl::optional<uart::config<driver>>
  try_match (ktl::string_view str)
  {
    if (str == "qemu")
      {
        return uart::config<driver> (QEMU_CONFIG);
      }
    return base::try_match (str);
  }

  template <class IoProvider>
  void
  init (IoProvider &io)
  {
    // Other line control settings were initialized by the hardware or the boot
    // loader and we just use them as they are.
    auto lcr = line_control_register::get ().read_from (io.io ());
    lcr.set_fifo_enable (true).write_to (io.io ());

    auto cr = control_register::get ().from_value (0);
    cr.set_tx_enable (true).set_uart_enable (true).write_to (io.io ());
  }

  template <class IoProvider>
  [[nodiscard]] bool
  tx_ready (IoProvider &io)
  {
    return flag_register::get ().read_from (io.io ()).tx_fifo_empty ();
  }

  template <class IoProvider, typename It1, typename It2>
  auto
  write (IoProvider &io, bool, It1 it, const It2 &)
  {
    data_register::get ().from_value (0).set_data (*it).write_to (io.io ());
    return ++it;
  }

  template <class IoProvider>
  [[nodiscard]] ktl::optional<uint8_t>
  read (IoProvider &io)
  {
    if (flag_register::get ().read_from (io.io ()).rx_fifo_empty ())
      {
        return ktl::nullopt;
      }
    return static_cast<uint8_t> (
        data_register::get ().read_from (io.io ()).data ());
  }

  template <class IoProvider>
  void
  enable_tx_interrupt (IoProvider &io, bool enable = true)
  {
    auto imscr
        = interrupt_mask_set_clear_register::get ().read_from (io.io ());
    imscr.set_tx (enable).write_to (io.io ());
  }

  template <class IoProvider>
  void
  enable_rx_interrupt (IoProvider &io, bool enable = true)
  {
    auto imscr
        = interrupt_mask_set_clear_register::get ().read_from (io.io ());
    imscr.set_rx (enable).set_rx_timeout (enable).write_to (io.io ());
  }

  template <typename IoProvider, typename IrqProvider>
  void
  init_interrupt (IoProvider &io, IrqProvider &irq)
  {
    // Clear any pending interrupts.
    auto icr = interrupt_clear_register::get ().from_value (0x3ff);
    icr.write_to (io.io ());

    // Set the fifo trigger levels to fastest trigger (1/8 capacity).
    auto fifo = interrupt_fifo_level_select_register::get ().from_value (0);
    fifo.set_rx (interrupt_fifo_level_select_register::level::ONE_EIGHTH)
        .set_tx (interrupt_fifo_level_select_register::level::ONE_EIGHTH)
        .write_to (io.io ());

    // enable receive interrupts and then finally enable reception itself.
    // Transmit interrupts are enabled only when there is a blocked writer.
    enable_rx_interrupt (io);
    auto cr = control_register::get ().read_from (io.io ());
    cr.set_rx_enable (true).write_to (io.io ());

    irq.set_interrupts_enabled (true);
  }

  template <class IoProvider, typename Lock, typename Waiter, typename Tx,
            typename Rx>
  void
  interrupt (IoProvider &io, Lock &lck, Waiter &waiter, Tx &&tx, Rx &&rx)
  {
    auto &&tx_cb = ktl::forward<Tx> (tx);
    auto &&rx_cb = ktl::forward<Rx> (rx);
    auto misr = interrupt_masked_status_register::get ().read_from (io.io ());
    if (misr.rx_timeout () || misr.rx ())
      {
        bool full = false;
        while (!full
               && !flag_register::get ().read_from (io.io ()).rx_fifo_empty ())
          {
            auto rx_irq = rx_interrupt (
                lck,
                [&] ()
                  {
                    return static_cast<uint8_t> (
                        data_register::get ().read_from (io.io ()).data ());
                  },
                [&] ()
                  {
                    // if the buffer is full, disable the receive interrupt instead
                    // and stop checking.
                    enable_rx_interrupt (io, false);
                    full = true;
                  });
            rx_cb (rx_irq);
          }
      }
    if (misr.tx ())
      {
        auto tx_irq = tx_interrupt (lck, waiter, [&] ()
                                      { enable_tx_interrupt (io, false); });
        tx_cb (tx_irq);
      }
  }
};

} // namespace uart::pl011

#endif // LIB_UART_PL011_H
