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
// Legacy dual Intel 8259A PIC remap & disable driver built on lib/hwreg/pio.h.

#include <arch/apic.h>

#include <stdint.h>

#include <lib/hwreg/bitfields.h>
#include <lib/hwreg/pio.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>

namespace
{

constexpr uint16_t PIC1_IO_BASE = 0x0020;
constexpr uint16_t PIC2_IO_BASE = 0x00a0;
constexpr uint16_t IO_DELAY_PORT = 0x0080;

constexpr uint32_t PIC_OFF_CMD = 0;
constexpr uint32_t PIC_OFF_DATA = 1;

// Remap PIC1 to 0x20..0x27 and PIC2 to 0x28..0x2f so any spurious 8259A IRQ7/15
// never collides with architectural CPU exception vectors 0..31.
constexpr uint8_t PIC1_VECTOR_OFFSET = 0x20;
constexpr uint8_t PIC2_VECTOR_OFFSET = 0x28;
constexpr uint8_t PIC1_CASCADE_IRQ2_MASK = 0x04;
constexpr uint8_t PIC2_CASCADE_IDENTITY = 0x02;
constexpr uint8_t PIC_MASK_ALL = 0xff;

class pic_icw1_reg : public hwreg::register_base<pic_icw1_reg, uint8_t>
{
public:
  DEF_BIT (4, init);
  DEF_BIT (0, icw4_needed);

  static hwreg::register_addr<pic_icw1_reg>
  get () noexcept
  {
    return { PIC_OFF_CMD };
  }
};

class pic_icw4_reg : public hwreg::register_base<pic_icw4_reg, uint8_t>
{
public:
  DEF_BIT (0, mode_8086);

  static hwreg::register_addr<pic_icw4_reg>
  get () noexcept
  {
    return { PIC_OFF_DATA };
  }
};

class pic_data_reg : public hwreg::register_base<pic_data_reg, uint8_t>
{
public:
  DEF_FIELD (7, 0, value);

  static hwreg::register_addr<pic_data_reg>
  get () noexcept
  {
    return { PIC_OFF_DATA };
  }
};

inline void
io_wait () noexcept
{
  const hwreg::register_direct_pio delay_io (IO_DELAY_PORT);
  delay_io.write<uint8_t> (0, 0);
}

} // namespace

void
x86_pic8259_disable () noexcept
{
  LX_ASSERT (arch_irqs_disabled ());

  hwreg::register_direct_pio pic1 (PIC1_IO_BASE);
  hwreg::register_direct_pio pic2 (PIC2_IO_BASE);

  // Mask all lines first before issuing the ICW1..ICW4 initialization sequence.
  pic_data_reg::get ().from_value (PIC_MASK_ALL).write_to (&pic1);
  pic_data_reg::get ().from_value (PIC_MASK_ALL).write_to (&pic2);
  io_wait ();

  // ICW1: begin cascaded initialization sequence requiring ICW4.
  pic_icw1_reg::get ()
      .from_value (0)
      .set_init (1)
      .set_icw4_needed (1)
      .write_to (&pic1);
  io_wait ();
  pic_icw1_reg::get ()
      .from_value (0)
      .set_init (1)
      .set_icw4_needed (1)
      .write_to (&pic2);
  io_wait ();

  // ICW2: vector offsets (0x20 and 0x28).
  pic_data_reg::get ().from_value (PIC1_VECTOR_OFFSET).write_to (&pic1);
  io_wait ();
  pic_data_reg::get ().from_value (PIC2_VECTOR_OFFSET).write_to (&pic2);
  io_wait ();

  // ICW3: cascade wiring (slave on IRQ2 of master, slave identity = 2).
  pic_data_reg::get ().from_value (PIC1_CASCADE_IRQ2_MASK).write_to (&pic1);
  io_wait ();
  pic_data_reg::get ().from_value (PIC2_CASCADE_IDENTITY).write_to (&pic2);
  io_wait ();

  // ICW4: 8086/88 mode.
  pic_icw4_reg::get ().from_value (0).set_mode_8086 (1).write_to (&pic1);
  io_wait ();
  pic_icw4_reg::get ().from_value (0).set_mode_8086 (1).write_to (&pic2);
  io_wait ();

  // OCW1: mask all 16 legacy IRQ lines permanently.
  pic_data_reg::get ().from_value (PIC_MASK_ALL).write_to (&pic1);
  pic_data_reg::get ().from_value (PIC_MASK_ALL).write_to (&pic2);
  io_wait ();
}
