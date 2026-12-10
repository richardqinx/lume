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
 * Adapted from Fuchsia Zircon's lib/uart/ns8250.h (BSD-style license).
 */
// 8250 / 16550A / 16750 / PXA UART driver (MMIO8, MMIO32, and x86 PIO).

#ifndef LIB_UART_NS8250_H
#define LIB_UART_NS8250_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <ktl/utility.h>
#include <lib/acpi_lite/debug_port.h>
#include <lib/hwreg/bitfields.h>
#include <lib/uart/interrupt.h>
#include <lib/uart/uart.h>
#include <lume/assert.h>

namespace uart::ns8250
{

inline constexpr uint32_t DEFAULT_BAUD_RATE = 115200;
inline constexpr uint32_t MAX_BAUD_RATE = 115200;

inline constexpr uint8_t FIFO_DEPTH_16750 = 64;
inline constexpr uint8_t FIFO_DEPTH_16550A = 16;
inline constexpr uint8_t FIFO_DEPTH_PXA = 64;
inline constexpr uint8_t FIFO_DEPTH_GENERIC = 1;

// Traditional x86 COM1 configuration.
inline constexpr pio_config LEGACY_CONFIG{ .base = 0x3f8, .irq = 4 };

enum class interrupt_type : uint8_t
{
  MODEM_STATUS = 0b0000,
  NONE = 0b0001,
  TX_EMPTY = 0b0010,
  RX_DATA_AVAILABLE = 0b0100,
  RX_LINE_STATUS = 0b0110,
  CHAR_TIMEOUT = 0b1100,
};

class rx_buffer_register
    : public hwreg::register_base<rx_buffer_register, uint8_t>
{
public:
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<rx_buffer_register> (0);
  }
};

class tx_buffer_register
    : public hwreg::register_base<tx_buffer_register, uint8_t>
{
public:
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<tx_buffer_register> (0);
  }
};

template <driver_id Id>
class interrupt_enable_register_base
    : public hwreg::register_base<interrupt_enable_register_base<Id>, uint8_t>
{
  using self_type = interrupt_enable_register_base<Id>;
  static constexpr bool IS_PXA = (Id == driver_id::NS8250_PXA);

public:
  // PXA variant has some additional important bits at the top of the register.
  DEF_COND_BIT (7, dma_request_enable, IS_PXA);
  DEF_COND_BIT (6, uart_enable, IS_PXA);
  DEF_COND_BIT (5, nrz_coding_enable, IS_PXA);
  DEF_COND_BIT (4, receiver_time_out, IS_PXA);
  DEF_COND_RSVDZ_FIELD (7, 4, !IS_PXA);

  DEF_BIT (3, modem_status);
  DEF_BIT (2, line_status);
  DEF_BIT (1, tx_empty);
  DEF_BIT (0, rx_available);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<self_type> (1);
  }
};

using interrupt_enable_register
    = interrupt_enable_register_base<driver_id::NONE>;

class interrupt_ident_register
    : public hwreg::register_base<interrupt_ident_register, uint8_t>
{
public:
  DEF_FIELD (7, 6, fifos_enabled);
  DEF_BIT (5, extended_fifo_enabled);
  DEF_RSVDZ_BIT (4);
  DEF_ENUM_FIELD (interrupt_type, 3, 0, interrupt_id);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<interrupt_ident_register> (2);
  }
};

template <driver_id Id>
class fifo_control_register_base
    : public hwreg::register_base<fifo_control_register_base<Id>, uint8_t>
{
  using self_type = fifo_control_register_base<Id>;
  static constexpr bool IS_PXA = (Id == driver_id::NS8250_PXA);
  static constexpr bool IS_NORMAL = !IS_PXA;

public:
  DEF_FIELD (7, 6, receiver_trigger);

  // PXA specific registers.
  DEF_COND_BIT (5, peripheral_bus_32bit, IS_PXA);
  DEF_COND_BIT (4, trailing_bytes, IS_PXA);
  DEF_COND_BIT (3, transmit_trigger, IS_PXA);

  DEF_COND_BIT (5, extended_fifo_enable, IS_NORMAL);
  DEF_COND_RSVDZ_BIT (4, IS_NORMAL);
  DEF_COND_BIT (3, dma_mode, IS_NORMAL);
  DEF_BIT (2, tx_fifo_reset);
  DEF_BIT (1, rx_fifo_reset);
  DEF_BIT (0, fifo_enable);

  static constexpr uint8_t MAX_TRIGGER_LEVEL = 0b11;

  static auto
  get () noexcept
  {
    return hwreg::register_addr<self_type> (2);
  }
};

using fifo_control_register = fifo_control_register_base<driver_id::NONE>;

class line_control_register
    : public hwreg::register_base<line_control_register, uint8_t>
{
public:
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
    : public hwreg::register_base<modem_control_register, uint8_t>
{
public:
  DEF_RSVDZ_FIELD (7, 6);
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
    : public hwreg::register_base<line_status_register, uint8_t>
{
public:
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
    : public hwreg::register_base<modem_status_register, uint8_t>
{
public:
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

class scratch_register : public hwreg::register_base<scratch_register, uint8_t>
{
public:
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<scratch_register> (7);
  }
};

class divisor_latch_lower_register
    : public hwreg::register_base<divisor_latch_lower_register, uint8_t>
{
public:
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<divisor_latch_lower_register> (0);
  }
};

class divisor_latch_upper_register
    : public hwreg::register_base<divisor_latch_upper_register, uint8_t>
{
public:
  DEF_FIELD (7, 0, data);

  static auto
  get () noexcept
  {
    return hwreg::register_addr<divisor_latch_upper_register> (1);
  }
};

inline constexpr uint32_t IO_SLOTS = 8;

template <driver_id Id, typename ConfigType, io_register_type IoRegType,
          io_slot_type<IoRegType> IoSlots
          = static_cast<io_slot_type<IoRegType>> (IO_SLOTS)>
class driver_impl
    : public driver_base<driver_impl<Id, ConfigType, IoRegType, IoSlots>, Id,
                         ConfigType, IoRegType, IoSlots>
{
public:
  using base = driver_base<driver_impl<Id, ConfigType, IoRegType, IoSlots>, Id,
                           ConfigType, IoRegType, IoSlots>;

  using fifo_control_reg = fifo_control_register_base<Id>;
  using interrupt_enable_reg = interrupt_enable_register_base<Id>;

  static constexpr auto DEVICETREE_BINDINGS = [] ()
    {
      if constexpr (Id == driver_id::NS8250_MMIO32
                    || Id == driver_id::NS8250_MMIO8)
        {
          return ktl::array<ktl::string_view, 6>{
            "ns8250", "ns16450", "ns16550a", "ns16550", "ns16750", "ns16850",
          };
        }
      else if constexpr (Id == driver_id::NS8250_PXA)
        {
          return ktl::array<ktl::string_view, 1>{ "spacemit,pxa-uart" };
        }
      else
        {
          return ktl::array<ktl::string_view, 0>{};
        }
    }();

  static constexpr ktl::string_view CONFIG_NAME = [] () -> ktl::string_view
    {
      switch (Id)
        {
        case driver_id::NS8250_PIO:
          return "ioport";
#if defined(__i386__) || defined(__x86_64__)
        case driver_id::NS8250_MMIO32:
          return "mmio";
#endif
        case driver_id::NS8250_MMIO8:
          return "ns8250-8bit";
        case driver_id::NS8250_PXA:
          return "pxa";
        default:
          return "ns8250";
        }
    }();

  using base::try_match;

  static ktl::optional<uart::config<driver_impl>>
  try_match (const acpi_lite::acpi_debug_port_descriptor &debug_port) noexcept
  {
    if constexpr (Id == driver_id::NS8250_MMIO32)
      {
        if (debug_port.type
            == acpi_lite::acpi_debug_port_descriptor::port_type::MMIO)
          {
            return uart::config<driver_impl> (
                ConfigType{ .mmio_phys = debug_port.address });
          }
      }
    else if constexpr (Id == driver_id::NS8250_PIO)
      {
        if (debug_port.type
            == acpi_lite::acpi_debug_port_descriptor::port_type::PIO)
          {
            return uart::config<driver_impl> (ConfigType{
                .base = static_cast<uint16_t> (debug_port.address) });
          }
      }
    return ktl::nullopt;
  }

  static ktl::optional<uart::config<driver_impl>>
  try_match (ktl::string_view str)
  {
    if constexpr (Id == driver_id::NS8250_PIO)
      {
        if (str == "legacy")
          {
            return uart::config<driver_impl>{ LEGACY_CONFIG };
          }
      }
    return base::try_match (str);
  }

  static bool
  try_select (const devicetree::property_decoder &decoder)
  {
    if constexpr (Id == driver_id::NS8250_PIO)
      {
        return false;
      }
    else
      {
        // Check that the compatible property contains a compatible devicetree
        // binding.
        if (!base::try_select (decoder))
          {
            return false;
          }
        if constexpr (Id == driver_id::NS8250_PXA)
          {
            // Nothing else to match from the device tree node.
            return true;
          }

        auto [io_width_prop, reg_shift_prop]
            = decoder.find_properties ("reg-io-width", "reg-shift");

        ktl::optional<uint32_t> io_width
            = io_width_prop ? io_width_prop->as_u32 () : ktl::nullopt;
        ktl::optional<uint32_t> reg_shift
            = reg_shift_prop ? reg_shift_prop->as_u32 () : ktl::nullopt;

        if constexpr (Id == driver_id::NS8250_MMIO32)
          {
            return io_width == 4 && reg_shift == 2;
          }
        else
          {
            return io_width.value_or (1) == 1 && reg_shift.value_or (0) == 0;
          }
      }
  }

  template <typename... Args>
  explicit driver_impl (Args &&...args) noexcept
      : base (ktl::forward<Args> (args)...)
  {
  }

  template <class IoProvider>
  void
  init (IoProvider &io)
  {
    // Configure transmission first. The PXA variant needs its distinct IER
    // and FIFO-control fields while preserving the UART enable bit.
    if constexpr (Id == driver_id::NS8250_PXA)
      {
        auto ier = interrupt_enable_reg::get ().from_value (0);
        ier.set_uart_enable (true);
        ier.write_to (io.io ());

        auto fcr = fifo_control_reg::get ().from_value (0);
        fcr.set_fifo_enable (true)
            .set_rx_fifo_reset (true)
            .set_tx_fifo_reset (true)
            .set_receiver_trigger (0)
            .set_transmit_trigger (1);
        fcr.write_to (io.io ());
      }
    else
      {
        auto ier = interrupt_enable_reg::get ().read_from (io.io ());
        ier.set_rx_available (false)
            .set_tx_empty (false)
            .set_line_status (false)
            .set_modem_status (false);
        ier.write_to (io.io ());

        // Extended FIFO mode must be enabled while the divisor latch is. Be sure
        // to preserve the line controls, modulo divisor latch access, which
        // should be disabled immediately after configuring the FIFO.
        auto lcr = line_control_register::get ().read_from (io.io ());
        lcr.set_divisor_latch_access (true).write_to (io.io ());

        auto fcr = fifo_control_reg::get ().from_value (0);
        fcr.set_fifo_enable (true)
            .set_extended_fifo_enable (true)
            .set_rx_fifo_reset (true)
            .set_tx_fifo_reset (true)
            .set_receiver_trigger (fifo_control_reg::MAX_TRIGGER_LEVEL);
        fcr.write_to (io.io ());

        // Commit divisor by clearing the latch.
        lcr.set_divisor_latch_access (false).write_to (io.io ());
      }

    // Drive flow control bits high since we don't actively manage them.
    auto mcr = modem_control_register::get ().from_value (0);
    mcr.set_data_terminal_ready (true).set_request_to_send (true).write_to (
        io.io ());

    // Figure out the FIFO depth.
    auto iir = interrupt_ident_register::get ().read_from (io.io ());
    if (iir.fifos_enabled ())
      {
        if constexpr (Id == driver_id::NS8250_PXA)
          {
            m_fifo_depth = FIFO_DEPTH_PXA;
          }
        else
          {
            // This is a 16750 or a 16550A.
            m_fifo_depth = iir.extended_fifo_enabled () ? FIFO_DEPTH_16750
                                                        : FIFO_DEPTH_16550A;
          }
      }
    else
      {
        m_fifo_depth = FIFO_DEPTH_GENERIC;
      }
  }

  template <class IoProvider>
  void
  set_line_control (IoProvider &io, ktl::optional<data_bits> db,
                    ktl::optional<parity> par, ktl::optional<stop_bits> sb)
  {
    constexpr uint32_t divisor = MAX_BAUD_RATE / DEFAULT_BAUD_RATE;

    line_control_register::get ()
        .from_value (0)
        .set_divisor_latch_access (true)
        .write_to (io.io ());

    divisor_latch_lower_register::get ()
        .from_value (0)
        .set_data (static_cast<uint8_t> (divisor))
        .write_to (io.io ());
    divisor_latch_upper_register::get ()
        .from_value (0)
        .set_data (static_cast<uint8_t> (divisor >> 8))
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
    return line_status_register::get ()
        .read_from (io.io ())
        .tx_register_empty ();
  }

  template <class IoProvider, typename It1, typename It2>
  auto
  write (IoProvider &io, bool, It1 it, const It2 &end)
  {
    // The FIFO is empty now and we know the size, so fill it completely.
    auto tx = tx_buffer_register::get ().from_value (0);
    auto space = m_fifo_depth;
    do
      {
        tx.set_data (*it).write_to (io.io ());
      }
    while (++it != end && --space > 0);
    return it;
  }

  template <class IoProvider>
  [[nodiscard]] ktl::optional<uint8_t>
  read (IoProvider &io)
  {
    if (line_status_register::get ().read_from (io.io ()).data_ready ())
      {
        return rx_buffer_register::get ().read_from (io.io ()).data ();
      }
    return ktl::nullopt;
  }

  template <class IoProvider>
  void
  enable_tx_interrupt (IoProvider &io, bool enable = true)
  {
    auto ier = interrupt_enable_reg::get ().read_from (io.io ());
    ier.set_tx_empty (enable).write_to (io.io ());
  }

  template <class IoProvider>
  void
  enable_rx_interrupt (IoProvider &io, bool enable = true)
  {
    auto ier = interrupt_enable_reg::get ().read_from (io.io ());
    ier.set_rx_available (enable).write_to (io.io ());
  }

  template <typename IoProvider, typename IrqProvider>
  void
  init_interrupt (IoProvider &io, IrqProvider &irq)
  {
    if constexpr (Id == driver_id::NS8250_PIO
                  || Id == driver_id::NS8250_MMIO32)
      {
        // On these variants, enabling the IRQ after programming the UART
        // can prevent the receive interrupt from ever firing.
        irq.set_interrupts_enabled (true);
      }

    // enable receive interrupts.
    enable_rx_interrupt (io);

    // Modem Control Register: Auxiliary Output 2 is another irq enable bit.
    auto mcr = modem_control_register::get ().read_from (io.io ());
    mcr.set_auxiliary_out_2 (true).write_to (io.io ());

    if constexpr (Id == driver_id::NS8250_MMIO8 || Id == driver_id::NS8250_PXA)
      {
        // These level-triggered variants can enable the IRQ after hardware
        // setup without losing an interrupt edge.
        irq.set_interrupts_enabled (true);
      }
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
    while ((id = iir.read_from (io.io ()).interrupt_id ())
           != interrupt_type::NONE)
      {
        // Reading lsr will clear RX_LINE_STATUS signal.
        auto lsr = line_status_register::get ().read_from (io.io ());

        // Notify TX.
        if (lsr.tx_register_empty ())
          {
            auto tx_irq = tx_interrupt (
                lck, waiter, [&] () { enable_tx_interrupt (io, false); });
            tx_cb (tx_irq);
          }

        // Drain RX while the line status bit is ready.
        bool should_drain_rx = true;
        for (; should_drain_rx && lsr.data_ready ();
             lsr = line_status_register::get ().read_from (io.io ()))
          {
            auto rx_irq = rx_interrupt (
                lck,
                [&] ()
                  {
                    return rx_buffer_register::get ()
                        .read_from (io.io ())
                        .data ();
                  },
                [&] ()
                  {
                    // if the buffer is full, disable the receive interrupt instead
                    // and exit the loop.
                    enable_rx_interrupt (io, false);
                    should_drain_rx = false;
                  });
            rx_cb (rx_irq);
          }
      }
  }

protected:
  uint8_t m_fifo_depth = FIFO_DEPTH_GENERIC;
};

using mmio32_driver = driver_impl<driver_id::NS8250_MMIO32, mmio_config,
                                  io_register_type::MMIO32>;

using mmio8_driver = driver_impl<driver_id::NS8250_MMIO8, mmio_config,
                                 io_register_type::MMIO8>;

using pio_driver
    = driver_impl<driver_id::NS8250_PIO, pio_config, io_register_type::PIO>;

using pxa_driver = driver_impl<driver_id::NS8250_PXA, mmio_config,
                               io_register_type::MMIO32>;

} // namespace uart::ns8250

#endif // LIB_UART_NS8250_H
