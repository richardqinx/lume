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
 * Adapted from Fuchsia Zircon's lib/uart/uart.h (BSD-style license).
 */
// Generic freestanding UART driver framework (ZBI-free).

#ifndef LIB_UART_UART_H
#define LIB_UART_UART_H

#include <stddef.h>
#include <stdint.h>

#include <kbl/enum_bits.h>
#include <ktl/algorithm.h>
#include <ktl/array.h>
#include <ktl/bit.h>
#include <ktl/byte.h>
#include <ktl/concepts.h>
#include <ktl/limits.h>
#include <ktl/optional.h>
#include <ktl/span.h>
#include <ktl/string_view.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <ktl/variant.h>
#include <lib/arch/intrin.h>
#include <lib/devicetree/devicetree.h>
#include <lib/hwreg/mmio.h>
#include <lib/hwreg/pio.h>
#include <lib/uart/chars-from.h>
#include <lib/uart/sync.h>
#include <stdio.h>
#include <lume/assert.h>
#include <lume/thread_annotations.h>

namespace acpi_lite
{
struct acpi_debug_port_descriptor;
} // namespace acpi_lite

namespace uart
{

// IRQ trigger and polarity flags for MMIO UART configurations.
enum class irq_flags : uint32_t
{
  NONE = 0,
  EDGE_TRIGGERED = 1u << 0,
  LEVEL_TRIGGERED = 1u << 1,
  POLARITY_LOW = 1u << 2,
  POLARITY_HIGH = 1u << 3,
};
KBL_ENABLE_ENUM_BITS (irq_flags)

// Driver kind discriminator (replaces Zircon's ZBI_KERNEL_DRIVER_* constants).
enum class driver_id : uint32_t
{
  NONE = 0,
  NS8250_MMIO32 = 1,
  NS8250_MMIO8 = 2,
  NS8250_PIO = 3,
  NS8250_PXA = 4,
  DW8250 = 5,
  PL011 = 6,
};

// Stub configuration for drivers without hardware resources (e.g. null).
struct stub_config
{
  constexpr bool operator== (const stub_config &) const noexcept = default;
};

// Configuration for MMIO-backed UART drivers.
struct mmio_config
{
  uint64_t mmio_phys = 0;
  uint32_t irq = 0;
  uint32_t flags = 0;

  constexpr bool operator== (const mmio_config &) const noexcept = default;
};

// Configuration for x86 I/O-port-backed UART drivers.
struct pio_config
{
  uint16_t base = 0;
  uint32_t irq = 0;

  constexpr bool operator== (const pio_config &) const noexcept = default;
};

// Tagged configuration type, used to represent the configuration of `Driver`
// even if multiple types of driver have the same `config_type`.
template <typename Driver> class config
{
public:
  using uart_type = Driver;
  using config_type = typename Driver::config_type;

  constexpr config () = default;
  constexpr explicit config (const config_type &cfg) noexcept : m_config (cfg)
  {
  }

  constexpr config_type *
  operator->() noexcept
  {
    return &m_config;
  }

  constexpr const config_type *
  operator->() const noexcept
  {
    return &m_config;
  }

  constexpr config_type &
  operator* () noexcept
  {
    return m_config;
  }

  constexpr const config_type &
  operator* () const noexcept
  {
    return m_config;
  }

  [[nodiscard]] constexpr bool
  operator== (const config &rhs) const noexcept
  {
    return m_config == rhs.m_config;
  }

  template <typename OtherDriver>
  [[nodiscard]] constexpr bool
  operator== (const config<OtherDriver> &) const noexcept
  {
    return false;
  }

  [[nodiscard]] ktl::span<const ktl::byte>
  as_bytes () const noexcept
  {
    return { reinterpret_cast<const ktl::byte *> (&m_config),
             sizeof (m_config) };
  }

private:
  config_type m_config{};
};

enum class data_bits : uint8_t
{
  BITS_5,
  BITS_6,
  BITS_7,
  BITS_8,
};

enum class parity : uint8_t
{
  NONE,
  EVEN,
  ODD,
};

enum class stop_bits : uint8_t
{
  BITS_1,
  BITS_2,
};

template <typename ConfigType>
inline ktl::optional<ConfigType>
parse_config (ktl::string_view)
{
  static_assert (ktl::is_void_v<ConfigType>, "missing parse_config overload");
  return ktl::nullopt;
}

template <typename ConfigType>
inline void
unparse_config (const ConfigType &, FILE *)
{
  static_assert (ktl::is_void_v<ConfigType>,
                 "missing unparse_config overload");
}

enum class io_register_type : uint8_t
{
  // Null/Stub drivers.
  NONE,
  // mmio is performed without any scaling what so ever, this means that
  // registers offsets are treated as byte offsets from the base address.
  MMIO8,
  // mmio is performed with an scaling factor of 4, this means that register
  // offsets are treated as 4-byte offsets from the base address.
  MMIO32,
  PIO,
};

template <io_register_type IoRegType>
using io_slot_type
    = ktl::conditional_t<IoRegType == io_register_type::PIO, uint16_t, size_t>;

inline constexpr size_t DYNAMIC_IO_SLOT = ktl::numeric_limits<size_t>::max ();

// Communicates the range where the configuration dictates the registers are
// located.
//
// it may need to be translated if the addressing used for the configuration is
// different from the one used for execution (e.g. physical and virtual
// addressing).
struct mmio_range
{
  [[nodiscard]] constexpr mmio_range
  aligned_to (uint64_t alignment) const noexcept
  {
    LX_DEBUG_ASSERT (alignment > 0);
    LX_DEBUG_ASSERT (ktl::has_single_bit (alignment));
    const uint64_t aligned_start = address & -alignment;
    const uint64_t aligned_end = (address + size + alignment - 1) & -alignment;
    return { .address = aligned_start, .size = aligned_end - aligned_start };
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return size == 0;
  }

  [[nodiscard]] constexpr uint64_t
  end () const noexcept
  {
    return address + size;
  }

  uint64_t address = 0;
  uint64_t size = 0;
};

// Communicates the range of I/O Ports that the device is using.
struct io_port_range
{
  // address of the first port in the address space that is used by the device.
  uint16_t base = 0;
  // Number of consecutive I/O Ports used by the device.
  uint32_t count = 0;
};

// this matches either a Driver API object or a kernel_driver wrapper
// instantiation for an mmio-based driver.
template <class Driver>
concept mmio_driver = requires (const Driver &driver) {
  { driver.mmio_range () } -> ktl::same_as<mmio_range>;
};

template <class Driver>
concept pio_driver
    = ktl::same_as<typename ktl::decay_t<Driver>::config_type, pio_config>;

template <class Driver>
concept non_mmio_driver = !mmio_driver<Driver>;

// CRTP helper base class for concrete UART hardware drivers.
//
// A hardware driver represents the device and its configuration, independently
// of any mapping or synchronization environment. It must be
// copy-constructible, trivially destructible, and contain no pointers so its
// configuration and hardware state can be handed from early boot code to the
// virtual kernel.
// The caller serializes access; the hardware driver does not lock itself.
//
// driver_base handles configuration-string matching and reproduction,
// devicetree compatible selection, and resource descriptions for IoProvider.
// Drivers can override ACPI debug-port matching. Unlike Zircon's original
// interface, Lume uses driver_id and mmio_config/pio_config without ZBI items.
//
// Hardware methods are templates taking an hwreg-compatible IoProvider;
// registers use read_from()/write_to() with the pointer from provider.io().
// Providers are constructed from config() and io_slots(). For MMIO8 and
// MMIO32, IoSlots counts register units of one and four bytes respectively;
// for PIO it counts consecutive I/O ports.
template <typename Driver, driver_id Id, typename ConfigType,
          io_register_type IoRegType,
          io_slot_type<IoRegType> IoSlots = DYNAMIC_IO_SLOT>
class driver_base
{
public:
  using config_type = ConfigType;

  // No devicetree bindings by default.
  static constexpr ktl::array<ktl::string_view, 0> DEVICETREE_BINDINGS{};
  // Register Io Type.
  static constexpr io_register_type IO_TYPE = IoRegType;
  static constexpr driver_id DRIVER_ID = Id;

  static ktl::optional<uart::config<Driver>>
  try_match (ktl::string_view str)
  {
    const auto name = Driver::CONFIG_NAME;
    if (str.substr (0, name.size ()) == name)
      {
        str.remove_prefix (name.size ());
        auto cfg = parse_config<ConfigType> (str);
        if (cfg)
          {
            return uart::config<Driver>{ *cfg };
          }
      }
    return ktl::nullopt;
  }

  // API to match DBG2 Table (ACPI). Currently only 16550 compatible uarts are
  // supported.
  static ktl::optional<uart::config<Driver>>
  try_match (const acpi_lite::acpi_debug_port_descriptor &)
  {
    return ktl::nullopt;
  }

  // API to match a devicetree bindings.
  static bool
  try_select (const devicetree::property_decoder &decoder)
  {
    if constexpr (Driver::DEVICETREE_BINDINGS.empty ())
      {
        return false;
      }
    else
      {
        auto compatible = decoder.find_property ("compatible");
        if (!compatible)
          {
            return false;
          }
        auto list = compatible->as_string_list ();
        if (!list)
          {
            return false;
          }
        return ktl::find_first_of (list->begin (), list->end (),
                                   Driver::DEVICETREE_BINDINGS.begin (),
                                   Driver::DEVICETREE_BINDINGS.end ())
               != list->end ();
      }
  }

  explicit driver_base (const config_type &cfg) noexcept : m_cfg (cfg) {}

  explicit driver_base (const uart::config<Driver> &tagged_cfg) noexcept
      : driver_base (*tagged_cfg)
  {
  }

  // API to reproduce a configuration string.
  void
  unparse (FILE *out) const
  {
    fprintf (out, "%.*s", static_cast<int> (Driver::CONFIG_NAME.size ()),
             Driver::CONFIG_NAME.data ());
    unparse_config<ConfigType> (m_cfg, out);
  }

  [[nodiscard]] const config_type &
  config () const noexcept
  {
    return m_cfg;
  }

  template <io_slot_type<IoRegType> Slots = IoSlots>
    requires (Slots != DYNAMIC_IO_SLOT)
  [[nodiscard]] constexpr io_slot_type<IoRegType>
  io_slots () const noexcept
  {
    return IoSlots;
  }

  [[nodiscard]] constexpr uart::mmio_range
  mmio_range () const noexcept
    requires (Driver::IO_TYPE == io_register_type::MMIO32)
  {
    return get_mmio_range<uint32_t> ();
  }

  [[nodiscard]] constexpr uart::mmio_range
  mmio_range () const noexcept
    requires (Driver::IO_TYPE == io_register_type::MMIO8)
  {
    return get_mmio_range<uint8_t> ();
  }

  [[nodiscard]] constexpr io_port_range
  ioports () const noexcept
    requires (pio_driver<Driver>)
  {
    return { .base = m_cfg.base, .count = io_slots () };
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

protected:
  config_type m_cfg;

private:
  template <typename MmioType>
  [[nodiscard]] constexpr uart::mmio_range
  get_mmio_range () const noexcept
  {
    return {
      .address = m_cfg.mmio_phys,
      .size = io_slots () * sizeof (MmioType),
    };
  }
};

// Default register I/O provider parameterized by ConfigType and IO_TYPE. io()
// yields the pointer accepted by hwreg read_from()/write_to(). The MMIO
// constructor with an explicit base uses an already mapped virtual
// address. Omitting the base uses identity-mapped MMIO; direct PIO uses the
// port base in the configuration. A custom provider can perform mapping in its
// constructor and use the same hardware driver unchanged.
template <typename ConfigType, io_register_type IoType>
class basic_io_provider;

// Specialization for stub drivers, such as null::driver.
template <typename ConfigType>
class basic_io_provider<ConfigType, io_register_type::NONE>
{
public:
  constexpr basic_io_provider (const ConfigType &, size_t) noexcept {}
  constexpr basic_io_provider (const ConfigType &, size_t,
                               volatile void *) noexcept
  {
  }

  constexpr basic_io_provider (const basic_io_provider &) = default;
  constexpr basic_io_provider (basic_io_provider &&) noexcept = default;
  constexpr basic_io_provider &operator= (const basic_io_provider &) = default;
  constexpr basic_io_provider &operator= (basic_io_provider &&) noexcept
      = default;

  [[nodiscard]] constexpr decltype (nullptr)
  io () noexcept
  {
    return nullptr;
  }
};

// The specialization used most commonly handles simple mmio devices.
template <io_register_type IoType> class basic_io_provider<mmio_config, IoType>
{
public:
  basic_io_provider (const mmio_config &, size_t, volatile void *base) noexcept
  {
    if constexpr (IoType == io_register_type::MMIO8)
      {
        m_io.template emplace<hwreg::register_mmio> (base);
      }
    else if constexpr (IoType == io_register_type::MMIO32)
      {
        m_io.template emplace<hwreg::register_mmio_scaled<uint32_t>> (base);
      }
    else
      {
        static_assert (IoType == io_register_type::MMIO8
                       || IoType == io_register_type::MMIO32);
      }
  }

  basic_io_provider (const mmio_config &cfg, size_t slots) noexcept
      : basic_io_provider (cfg, slots,
                           reinterpret_cast<volatile void *> (cfg.mmio_phys))
  {
  }

  basic_io_provider (const basic_io_provider &) = default;
  basic_io_provider (basic_io_provider &&) noexcept = default;
  basic_io_provider &operator= (const basic_io_provider &) = default;
  basic_io_provider &operator= (basic_io_provider &&) noexcept = default;

  [[nodiscard]] auto *
  io () noexcept
  {
    return &m_io;
  }

private:
  ktl::variant<hwreg::register_mmio, hwreg::register_mmio_scaled<uint32_t>>
      m_io{ ktl::in_place_index<0>, nullptr };
};

#if defined(__x86_64__) || defined(__i386__)
template <io_register_type IoType> class basic_io_provider<pio_config, IoType>
{
public:
  explicit basic_io_provider (const pio_config &cfg, uint16_t slots) noexcept
      : m_io (cfg.base)
  {
    static_assert (IoType == io_register_type::PIO);
    LX_DEBUG_ASSERT (slots > 0);
  }

  [[nodiscard]] auto *
  io () noexcept
  {
    return &m_io;
  }

private:
  hwreg::register_direct_pio m_io;
};
#endif

// No-op IrqProvider for polling-only environments. Useful in environments that
// cannot or do not want to use interrupts.
class null_irq_provider
{
public:
  null_irq_provider () = default;
  ~null_irq_provider () = default;

  // No copy, no move.
  null_irq_provider (const null_irq_provider &) = delete;
  null_irq_provider &operator= (const null_irq_provider &) = delete;
  null_irq_provider (null_irq_provider &&) = delete;
  null_irq_provider &operator= (null_irq_provider &&) = delete;

  void
  init () noexcept
  {
  }

  void
  set_interrupts_enabled (bool) noexcept
  {
  }
};

// Synchronized kernel driver wrapper combining a hardware UartDriver with
// compile-time IoProvider, SyncPolicy, and IrqProvider policies. The
// constructor forwards its arguments to UartDriver without initializing
// hardware. A copy of the hardware object can be handed to another wrapper
// with different mapping or locking policies (polling boot code vs blocking
// kernel use), preserving hardware state without calling init() again.
//
// Hardware-driver contract:
//   init(io) sets up polling output and input.
//   tx_ready(io) returns a contextually Boolean readiness value, which write
//     receives to carry information such as the number of free FIFO slots.
//   write(io, ready, begin, end) outputs at least one character when ready,
//     advances as far as convenient without passing end, and returns the
//     resulting iterator.
//   read(io) polls and returns an optional incoming character.
//   init_interrupt(io, irq) follows init() and permits interrupt delivery.
//   enable_tx_interrupt(io) arranges notification when output becomes ready.
//   interrupt(io, lock, waiter, tx, rx) services readiness using the callback
//     handles in interrupt.h. Receive handlers can read or mask RX when full;
//     transmit handlers can wake blocked writers or mask TX interrupts.
//   prepare_for_suspend(io, irq) and wakeup_from_suspend(io, irq) are optional
//     hardware hooks; driver_base supplies no-op defaults.
// All hardware accesses remain replaceable by a mock I/O provider.
template <class UartDriver,
          template <typename, io_register_type> class IoProvider,
          class SyncPolicy, class IrqProvider = null_irq_provider>
class kernel_driver
{
public:
  using waiter_type = typename SyncPolicy::waiter;

  template <typename LockPolicy>
  using guard_type = typename SyncPolicy::template guard<LockPolicy>;

  template <typename MemberOf>
  using lock_type = typename SyncPolicy::template lock<MemberOf>;

  using default_lock_policy = typename SyncPolicy::default_lock_policy;

  using uart_type = UartDriver;
  using config_type = typename UartDriver::config_type;

  static_assert (ktl::is_copy_constructible_v<uart_type>);
  static_assert (ktl::is_trivially_destructible_v<uart_type>);

  // this sets up the object but not the device itself. The device might
  // already have been set up by a previous instantiation's init function, or
  // might never actually be set up because this instantiation gets replaced
  // with a different one before ever calling init.
  template <typename... Args>
  explicit kernel_driver (Args &&...args)
      : m_uart (ktl::forward<Args> (args)...),
        m_io (m_uart.config (), m_uart.io_slots ())
  {
  }

  template <typename LockPolicy = default_lock_policy>
    requires (mmio_driver<UartDriver>)
  [[nodiscard]] constexpr uart::mmio_range
  mmio_range () const
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    return m_uart.mmio_range ();
  }

  template <typename LockPolicy = default_lock_policy>
    requires (pio_driver<UartDriver>)
  [[nodiscard]] constexpr io_port_range
  ioports () const
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    return m_uart.ioports ();
  }

  template <typename LockPolicy = default_lock_policy>
  [[nodiscard]] uart_type
  take_uart () &&
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    return ktl::move (m_uart);
  }

  // Returns a copy of the underlying uart config.
  template <typename LockPolicy = default_lock_policy>
  [[nodiscard]] config_type
  config () const
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    return m_uart.config ();
  }

  // Access IoProvider object.
  auto &
  io () noexcept
  {
    return m_io;
  }

  // Access IrqProvider object.
  auto &
  irq () noexcept
  {
    return m_irq;
  }

  // Set up the device for nonblocking output and polling input. if the device
  // is handed off from a different instantiation, this won't be called in the
  // new instantiation.
  template <typename LockPolicy = default_lock_policy>
  void
  init ()
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_uart.init (m_io);
  }

  // write out a string that parse_config() can read back to recreate the
  // driver state. this doesn't preserve the driver state, only the
  // configuration.
  template <typename LockPolicy = default_lock_policy>
  void
  unparse (FILE *out) const
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_uart.unparse (out);
  }

  // Configure the UART line control settings.
  //
  // An individual setting given by ktl::nullopt signifies that it should be
  // left as previously configured.
  //
  // Baud rate is currently configured together with the other line settings.
  template <typename LockPolicy = default_lock_policy>
  void
  set_line_control (ktl::optional<data_bits> db = data_bits::BITS_8,
                    ktl::optional<parity> par = parity::NONE,
                    ktl::optional<stop_bits> sb = stop_bits::BITS_1)
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_uart.set_line_control (m_io, db, par, sb);
  }

  template <typename LockPolicy = default_lock_policy, typename... Args>
  void
  init_interrupt (Args &&...args)
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_irq.init (ktl::forward<Args> (args)...);
    m_uart.init_interrupt (m_io, m_irq);
  }

  template <typename LockPolicy = default_lock_policy>
  void
  prepare_for_suspend ()
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_uart.prepare_for_suspend (m_io, m_irq);
  }

  template <typename LockPolicy = default_lock_policy>
  void
  wakeup_from_suspend ()
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_uart.wakeup_from_suspend (m_io, m_irq);
  }

  template <typename Tx, typename Rx>
  void
  interrupt (Tx &&tx, Rx &&rx) TA_NO_THREAD_SAFETY_ANALYSIS
  {
    // interrupt is responsible for properly acquiring and releasing sync where
    // needed.
    m_uart.interrupt (m_io, m_lock, m_waiter, ktl::forward<Tx> (tx),
                      ktl::forward<Rx> (rx));
  }

  // FILE-compatible output operation. Newlines are expanded to CRLF, but the
  // return value counts characters in the original string.
  template <typename LockPolicy = default_lock_policy, typename... Args>
  int
  write (ktl::string_view str, Args &&...waiter_args)
  {
    chars_from chars (str);
    auto it = chars.begin ();
    guard_type<LockPolicy> lck (&m_lock, __func__);
    while (it != chars.end ())
      {
        // wait until the UART is ready for write.
        auto ready = m_uart.tx_ready (m_io);
        while (!ready)
          {
            m_waiter.wait (
                lck,
                [this] ()
                  {
                    SyncPolicy::assert_held (m_lock);
                    m_uart.enable_tx_interrupt (m_io);
                  },
                ktl::forward<Args> (waiter_args)...);
            ready = m_uart.tx_ready (m_io);
          }
        // Advance the iterator by writing some.
        it = m_uart.write (m_io, ktl::move (ready), it, chars.end ());
      }
    return static_cast<int> (str.size ());
  }

  // this is a direct polling read, not used in interrupt-based operation.
  template <typename LockPolicy = default_lock_policy>
  auto
  read ()
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    return m_uart.read (m_io);
  }

  template <typename LockPolicy = default_lock_policy>
  void
  enable_rx_interrupt ()
  {
    guard_type<LockPolicy> lck (&m_lock, __func__);
    m_uart.enable_rx_interrupt (m_io);
  }

private:
  mutable lock_type<kernel_driver> m_lock;
  waiter_type m_waiter TA_GUARDED (m_lock);
  uart_type m_uart TA_GUARDED (m_lock);

  IoProvider<typename uart_type::config_type, uart_type::IO_TYPE> m_io;
  IrqProvider m_irq;
};

// Configuration codecs for the supported hardware configuration types.
template <>
ktl::optional<mmio_config> parse_config<mmio_config> (ktl::string_view str);

template <> void unparse_config (const mmio_config &cfg, FILE *out);

template <>
ktl::optional<pio_config> parse_config<pio_config> (ktl::string_view str);

template <> void unparse_config (const pio_config &cfg, FILE *out);

} // namespace uart

#endif // LIB_UART_UART_H
