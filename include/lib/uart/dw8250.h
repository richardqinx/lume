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
 * Adapted from Fuchsia Zircon's lib/uart/dw8250.h (BSD-style license).
 */
// Synopsys DesignWare APB 8250 UART driver (32-bit MMIO).

#ifndef LIB_UART_DW8250_H
#define LIB_UART_DW8250_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/bit.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <ktl/utility.h>
#include <lib/hwreg/bitfields.h>
#include <lib/uart/interrupt.h>
#include <lib/uart/uart.h>
#include <lume/assert.h>

namespace uart::dw8250
{

inline constexpr uint32_t DEFAULT_BAUD_RATE = 115200;
inline constexpr uint32_t MAX_BAUD_RATE = 115200;
inline constexpr uint8_t FIFO_DEPTH_MINIMUM = 16;

enum class interrupt_type : uint8_t
{
  MODEM_STATUS = 0b0000,
  NONE = 0b0001,
  TX_EMPTY = 0b0010,
  RX_DATA_AVAILABLE = 0b0100,
  RX_LINE_STATUS = 0b0110,
  DW_BUSY_DETECT = 0b0111,
  CHAR_TIMEOUT = 0b1100,
};

class rx_buffer_register
    : public hwreg::register_base<rx_buffer_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<rx_buffer_register> (0);
  }
};

class tx_buffer_register
    : public hwreg::register_base<tx_buffer_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<tx_buffer_register> (0);
  }
};

class interrupt_enable_register
    : public hwreg::register_base<interrupt_enable_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_BIT (7, programmable_thre_interrupt_mode_enable);
  DEF_RSVDZ_FIELD (6, 5);
  DEF_BIT (4, lsr_clear_status_on_read);
  DEF_BIT (3, modem_status);
  DEF_BIT (2, line_status);
  DEF_BIT (1, tx_empty);
  DEF_BIT (0, rx_available);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<interrupt_enable_register> (1);
  }
};

class interrupt_ident_register
    : public hwreg::register_base<interrupt_ident_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 6, fifos_enabled);
  DEF_RSVDZ_FIELD (5, 4);
  DEF_ENUM_FIELD (interrupt_type, 3, 0, interrupt_id);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<interrupt_ident_register> (2);
  }
};

class fifo_control_register
    : public hwreg::register_base<fifo_control_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 6, receiver_trigger);
  DEF_FIELD (5, 4, transmit_trigger);
  DEF_BIT (3, dma_mode);
  DEF_BIT (2, tx_fifo_reset);
  DEF_BIT (1, rx_fifo_reset);
  DEF_BIT (0, fifo_enable);

  static constexpr uint8_t RECEIVE_TRIGGER_1_CHAR = 0b00;
  static constexpr uint8_t RECEIVE_TRIGGER_QUARTER = 0b01;
  static constexpr uint8_t RECEIVE_TRIGGER_HALF = 0b10;
  static constexpr uint8_t RECEIVE_TRIGGER_2_LESS_THAN_FULL = 0b11;

  static constexpr uint8_t TRANSMIT_TRIGGER_EMPTY = 0b00;
  static constexpr uint8_t TRANSMIT_TRIGGER_2_CHAR = 0b01;
  static constexpr uint8_t TRANSMIT_TRIGGER_QUARTER = 0b10;
  static constexpr uint8_t TRANSMIT_TRIGGER_HALF = 0b11;

  static auto
  get () noexcept
  {
    return hwreg::register_addr<fifo_control_register> (2);
  }
};

class line_control_register
    : public hwreg::register_base<line_control_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_BIT (7, divisor_latch_access);
  DEF_BIT (6, break_control);
  DEF_BIT (5, stick_parity);
  DEF_BIT (4, even_parity);
  DEF_BIT (3, parity_enable);
  DEF_BIT (2, stop_bits);
  DEF_FIELD (1, 0, word_length);

  static constexpr uint8_t WORD_LENGTH_5 = 0b00;
  static constexpr uint8_t WORD_LENGTH_6 = 0b01;
  static constexpr uint8_t WORD_LENGTH_7 = 0b10;
  static constexpr uint8_t WORD_LENGTH_8 = 0b11;

  static constexpr uint8_t STOP_BITS_1 = 0b0;
  static constexpr uint8_t STOP_BITS_2 = 0b1;

  static auto
  get () noexcept
  {
    return hwreg::register_addr<line_control_register> (3);
  }
};

class modem_control_register
    : public hwreg::register_base<modem_control_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 7);
  DEF_BIT (6, irda_sir_mode_enable);
  DEF_BIT (5, automatic_flow_control_enable);
  DEF_BIT (4, loop);
  DEF_BIT (3, auxiliary_out_2);
  DEF_BIT (2, auxiliary_out_1);
  DEF_BIT (1, request_to_send);
  DEF_BIT (0, data_terminal_ready);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<modem_control_register> (4);
  }
};

class line_status_register
    : public hwreg::register_base<line_status_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 10);
  DEF_BIT (9, address_received);
  DEF_BIT (8, receive_fifo_error);
  DEF_BIT (7, error_in_rx_fifo);
  DEF_BIT (6, tx_empty);
  DEF_BIT (5, tx_register_empty);
  DEF_BIT (4, break_interrupt);
  DEF_BIT (3, framing_error);
  DEF_BIT (2, parity_error);
  DEF_BIT (1, overrun_error);
  DEF_BIT (0, data_ready);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<line_status_register> (5);
  }
};

class modem_status_register
    : public hwreg::register_base<modem_status_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_BIT (7, data_carrier_detect);
  DEF_BIT (6, ring_indicator);
  DEF_BIT (5, data_set_ready);
  DEF_BIT (4, clear_to_send);
  DEF_BIT (3, delta_data_carrier_detect);
  DEF_BIT (2, trailing_edge_ring_indicator);
  DEF_BIT (1, delta_data_set_ready);
  DEF_BIT (0, delta_clear_to_send);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<modem_status_register> (6);
  }
};

class scratch_register
    : public hwreg::register_base<scratch_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<scratch_register> (7);
  }
};

class divisor_latch_lower_register
    : public hwreg::register_base<divisor_latch_lower_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<divisor_latch_lower_register> (0);
  }
};

class divisor_latch_upper_register
    : public hwreg::register_base<divisor_latch_upper_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 8);
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<divisor_latch_upper_register> (1);
  }
};

// DW8250 value add registers:
class uart_status_register
    : public hwreg::register_base<uart_status_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 5);
  // Bits 4...1 are optional, present if cpr.FIFO_STAT is set.
  DEF_BIT (4, receive_fifo_full);
  DEF_BIT (3, receive_fifo_not_empty);
  DEF_BIT (2, transmit_fifo_empty);
  DEF_BIT (1, transmit_fifo_not_full);
  DEF_BIT (0, uart_busy);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<uart_status_register> (0x7c / 4);
  }
};

class transmit_fifo_level_register
    : public hwreg::register_base<transmit_fifo_level_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 12);
  // 12 bits: log2 + 1 of max fifo level 2048
  DEF_FIELD (11, 0, level);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<transmit_fifo_level_register> (0x80 / 4);
  }
};

class receive_fifo_level_register
    : public hwreg::register_base<receive_fifo_level_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 12);
  // 12 bits: log2 + 1 of max fifo level 2048
  DEF_FIELD (11, 0, level);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<receive_fifo_level_register> (0x84 / 4);
  }
};

class component_parameter_register
    : public hwreg::register_base<component_parameter_register, uint32_t>
{
public:
  DEF_RSVDZ_FIELD (31, 24);
  DEF_FIELD (23, 16, fifo_mode);
  DEF_RSVDZ_FIELD (15, 14);
  DEF_BIT (13, dma_extra);
  DEF_BIT (12, uart_add_encoded_params);
  DEF_BIT (11, shadow);
  DEF_BIT (10, fifo_stat);
  DEF_BIT (9, fifo_access);
  DEF_BIT (8, additional_feat);
  DEF_BIT (7, sir_lp_mode);
  DEF_BIT (6, sir_mode);
  DEF_BIT (5, thre_mode);
  DEF_BIT (4, afce_mode);
  DEF_RSVDZ_FIELD (3, 2);
  DEF_FIELD (1, 0, apb_data_width);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<component_parameter_register> (0xf4 / 4);
  }
};

inline constexpr size_t IO_SLOTS = 0x100;

// DesignWare hardware driver using scaled 32-bit MMIO accesses.
struct driver : public driver_base<driver, driver_id::DW8250, mmio_config,
                                   io_register_type::MMIO32, IO_SLOTS>
{
  using base = driver_base<driver, driver_id::DW8250, mmio_config,
                           io_register_type::MMIO32, IO_SLOTS>;

  static constexpr ktl::string_view CONFIG_NAME = "dw8250";
  static constexpr ktl::array<ktl::string_view, 2> DEVICETREE_BINDINGS{
    "snps,dw-apb-uart",
    "goog,goog-dw-apb-uart",
  };

  template <typename... Args>
  explicit driver (Args &&...args) noexcept
      : base (ktl::forward<Args> (args)...)
  {
  }

  static bool
  try_select (const devicetree::property_decoder &decoder)
  {
    // Check that the compatible property contains a compatible devicetree
    // binding.
    if (!base::try_select (decoder))
      {
        return false;
      }

    auto [io_width_prop, reg_shift_prop]
        = decoder.find_properties ("reg-io-width", "reg-shift");

    ktl::optional<uint32_t> io_width
        = io_width_prop ? io_width_prop->as_u32 () : ktl::nullopt;
    ktl::optional<uint32_t> reg_shift
        = reg_shift_prop ? reg_shift_prop->as_u32 () : ktl::nullopt;

    // Require four-byte accesses with register addresses shifted by two bits.
    return io_width == 4 && reg_shift == 2;
  }

  template <class IoProvider>
  void
  init (IoProvider &io)
  {
    // get basic config done so that tx functions. read the configuration
    // register.
    auto cpr = component_parameter_register::get ().read_from (io.io ());
    // if add encoded params is present, the cpr is a valid register.
    if (cpr.uart_add_encoded_params ())
      {
        m_fifo_depth = FIFO_DEPTH_MINIMUM;
        // 16...2048 byte fifos
        if (ktl::has_single_bit (cpr.fifo_mode ()))
          {
            m_fifo_depth = 16u * cpr.fifo_mode ();
          }
        // THRE mode allows programming the transmit interrupt fifo threshold to
        // something other than zero. it additionally changes the interpretation
        // of lsr.THRE to whether or not the transmit FIFO is full or not full,
        // which is generally more useful.
        m_thre_mode = cpr.thre_mode ();
        // FIFO status allows us to directly read how many bytes are in both the
        // transmit and receive FIFOs at any given point in time, which is
        // maximally useful for efficiently filling and reading them.
        m_fifo_stat = cpr.fifo_stat ();
      }

    // Disable all interrupts.
    auto ier = interrupt_enable_register::get ().from_value (0);
    ier.set_rx_available (false);
    ier.set_tx_empty (false);
    ier.set_line_status (false);
    ier.set_modem_status (false);
    // if present, set programmable THRE mode.
    if (m_thre_mode)
      {
        ier.set_programmable_thre_interrupt_mode_enable (true);
      }
    ier.write_to (io.io ());

    // Clear and set up the FIFO
    auto fcr = fifo_control_register::get ().from_value (0);
    fcr.set_fifo_enable (true);
    fcr.set_rx_fifo_reset (true);
    fcr.set_tx_fifo_reset (true);
    if (m_thre_mode)
      {
        fcr.set_transmit_trigger (
            fifo_control_register::TRANSMIT_TRIGGER_2_CHAR);
      }
    fcr.set_receiver_trigger (
        fifo_control_register::RECEIVE_TRIGGER_2_LESS_THAN_FULL);
    fcr.write_to (io.io ());

    // Drive flow control bits high since we don't actively manage them.
    auto mcr = modem_control_register::get ().from_value (0);
    mcr.set_data_terminal_ready (true).set_request_to_send (true).write_to (
        io.io ());
  }

  template <class IoProvider>
  void
  set_line_control (IoProvider &io, ktl::optional<data_bits> db,
                    ktl::optional<parity> par, ktl::optional<stop_bits> sb)
  {
    constexpr uint32_t divisor = MAX_BAUD_RATE / DEFAULT_BAUD_RATE;

    // Wait for the USR[0] bit to clear.
    wait_during_busy (io);

    line_control_register::get ()
        .from_value (0)
        .set_divisor_latch_access (true)
        .write_to (io.io ());

    divisor_latch_lower_register::get ()
        .from_value (0)
        .set_data (divisor)
        .write_to (io.io ());
    divisor_latch_upper_register::get ()
        .from_value (0)
        .set_data (divisor >> 8)
        .write_to (io.io ());

    auto lcr = line_control_register::get ()
                   .from_value (0)
                   .set_divisor_latch_access (false);

    if (db)
      {
        uint8_t word_length = line_control_register::WORD_LENGTH_8;
        switch (*db)
          {
          case data_bits::BITS_5:
            word_length = line_control_register::WORD_LENGTH_5;
            break;
          case data_bits::BITS_6:
            word_length = line_control_register::WORD_LENGTH_6;
            break;
          case data_bits::BITS_7:
            word_length = line_control_register::WORD_LENGTH_7;
            break;
          case data_bits::BITS_8:
            word_length = line_control_register::WORD_LENGTH_8;
            break;
          default:
            LX_PANIC ("Unknown data_bits (%u)",
                      static_cast<unsigned int> (*db));
          }
        lcr.set_word_length (word_length);
      }

    if (par)
      {
        lcr.set_parity_enable (*par != parity::NONE)
            .set_even_parity (*par == parity::EVEN);
      }

    if (sb)
      {
        uint8_t num_stop = line_control_register::STOP_BITS_1;
        switch (*sb)
          {
          case stop_bits::BITS_1:
            num_stop = line_control_register::STOP_BITS_1;
            break;
          case stop_bits::BITS_2:
            num_stop = line_control_register::STOP_BITS_2;
            break;
          default:
            LX_PANIC ("Unknown stop_bits (%u)",
                      static_cast<unsigned int> (*sb));
          }
        lcr.set_stop_bits (num_stop);
      }

    lcr.write_to (io.io ());
  }

  template <class IoProvider>
  [[nodiscard]] bool
  tx_ready (IoProvider &io)
  {
    if (m_fifo_stat) [[likely]]
      {
        // if fifo status is enabled, we can see if the tx fifo has any space by
        // looking at USR.TFNF.
        return uart_status_register::get ()
            .read_from (io.io ())
            .transmit_fifo_not_full ();
      }
    if (m_thre_mode)
      {
        // When programmable THRE mode is enabled, lsr.THRE represents whether or
        // not the TX FIFO is full or not. 1 == full, 0 == not full. return true
        // if it's not full.
        return !line_status_register::get ()
                    .read_from (io.io ())
                    .tx_register_empty ();
      }
    // The legacy meaning of this bit 1 == FIFO empty, 0 == not empty.
    return line_status_register::get ()
        .read_from (io.io ())
        .tx_register_empty ();
  }

  template <class IoProvider, typename It1, typename It2>
  auto
  write (IoProvider &io, bool, It1 it, const It2 &end)
  {
    auto tx = tx_buffer_register::get ().from_value (0);
    if (m_fifo_stat) [[likely]]
      {
        // With fifo status, we can read the current level of the fifo and write
        // as many characters as will fit.
        auto tfl = transmit_fifo_level_register::get ().read_from (io.io ());
        auto space = m_fifo_depth - tfl.level ();
        do
          {
            tx.set_data (*it).write_to (io.io ());
          }
        while (++it != end && --space > 0);
      }
    else if (m_thre_mode)
      {
        // With programmable THRE mode we can loop here until the TX is filled by
        // checking the status of lsr.THRE.
        do
          {
            tx.set_data (*it).write_to (io.io ());
          }
        while (++it != end
               && !line_status_register::get ()
                       .read_from (io.io ())
                       .tx_register_empty ());
      }
    else
      {
        // The FIFO is empty now and we know the size, so fill it completely.
        auto space = m_fifo_depth;
        do
          {
            tx.set_data (*it).write_to (io.io ());
          }
        while (++it != end && --space > 0);
      }
    return it;
  }

  template <class IoProvider>
  [[nodiscard]] ktl::optional<uint8_t>
  read (IoProvider &io)
  {
    if (line_status_register::get ().read_from (io.io ()).data_ready ())
      {
        return static_cast<uint8_t> (
            rx_buffer_register::get ().read_from (io.io ()).data ());
      }
    return ktl::nullopt;
  }

  template <class IoProvider>
  void
  enable_tx_interrupt (IoProvider &io, bool enable = true)
  {
    auto ier = interrupt_enable_register::get ().read_from (io.io ());
    ier.set_tx_empty (enable).write_to (io.io ());
  }

  template <class IoProvider>
  void
  enable_rx_interrupt (IoProvider &io, bool enable = true)
  {
    auto ier = interrupt_enable_register::get ().read_from (io.io ());
    ier.set_rx_available (enable).write_to (io.io ());
  }

  template <typename IoProvider, typename IrqProvider>
  void
  init_interrupt (IoProvider &io, IrqProvider &irq)
  {
    // enable receive interrupts.
    enable_rx_interrupt (io);
    // Since these are level triggered interrupts nominally, it's safe and
    // correct to enable the interrupt after configuring the hardware, since no
    // interrupt edges can be lost.
    irq.set_interrupts_enabled (true);
  }

  template <class IoProvider, typename Lock, typename Waiter, typename Tx,
            typename Rx>
  void
  interrupt (IoProvider &io, Lock &lck, Waiter &waiter, Tx &&tx, Rx &&rx)
  {
    auto &&tx_cb = ktl::forward<Tx> (tx);
    auto &&rx_cb = ktl::forward<Rx> (rx);
    auto iir = interrupt_ident_register::get ();
    interrupt_type id = interrupt_type::NONE;
    do
      {
        id = iir.read_from (io.io ()).interrupt_id ();
        switch (id)
          {
          case interrupt_type::NONE:
            break;
          case interrupt_type::RX_LINE_STATUS:
            // Reading lsr will clear RX_LINE_STATUS signal.
            line_status_register::get ().read_from (io.io ());
            break;
          case interrupt_type::RX_DATA_AVAILABLE:
          case interrupt_type::CHAR_TIMEOUT:
            {
              // Drain RX while the line status bit is ready. possible
              // optimization: be a bit more intelligent if the fifo status feature
              // is available and loop while reading the amount of bytes in the
              // fifo.
              bool should_drain_rx = true;
              auto lsr = line_status_register::get ().read_from (io.io ());
              for (; should_drain_rx && lsr.data_ready ();
                   lsr = line_status_register::get ().read_from (io.io ()))
                {
                  auto rx_irq = rx_interrupt (
                      lck,
                      [&] ()
                        {
                          return static_cast<uint8_t> (
                              rx_buffer_register::get ()
                                  .read_from (io.io ())
                                  .data ());
                        },
                      [&] ()
                        {
                          // if the buffer is full, disable the receive interrupt
                          // instead and exit the loop.
                          enable_rx_interrupt (io, false);
                          should_drain_rx = false;
                        });
                  rx_cb (rx_irq);
                }
              break;
            }
          case interrupt_type::TX_EMPTY:
            {
              auto tx_irq = tx_interrupt (
                  lck, waiter, [&] () { enable_tx_interrupt (io, false); });
              tx_cb (tx_irq);
              break;
            }
          case interrupt_type::MODEM_STATUS:
            // Reading MSR will clear MODEM_STATUS signal.
            modem_status_register::get ().read_from (io.io ());
            break;
          case interrupt_type::DW_BUSY_DETECT:
            // From the manual: "Master has tried to write to the Line Control
            // Register while the DW_apb_uart is busy (USR[0] is set to one)."
            // read the uart Status Register to clear it.
            uart_status_register::get ().read_from (io.io ());
            break;
          }
      }
    while (id != interrupt_type::NONE);
  }

  template <class IoProvider>
  void
  wait_during_busy (IoProvider &io)
  {
    // Wait for the busy bit in the USR register to be clear
    while (uart_status_register::get ().read_from (io.io ()).uart_busy ())
      {
        arch::yield ();
      }
  }

protected:
  uint32_t m_fifo_depth = FIFO_DEPTH_MINIMUM;
  bool m_thre_mode = false;
  bool m_fifo_stat = false;
};

} // namespace uart::dw8250

#endif // LIB_UART_DW8250_H
