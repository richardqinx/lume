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
 * Adapted from Fuchsia Zircon's lib/uart/all.h (BSD-style license).
 */
// Variant-backed dispatcher across all compiled-in UART drivers.

#ifndef LIB_UART_ALL_H
#define LIB_UART_ALL_H

#include <stddef.h>

#include <ktl/concepts.h>
#include <ktl/functional.h>
#include <ktl/optional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <ktl/variant.h>
#include <lib/hwreg/internal.h>
#include <lib/uart/dw8250.h>
#include <lib/uart/ns8250.h>
#include <lib/uart/null.h>
#include <lib/uart/pl011.h>
#include <lib/uart/uart.h>
#include <stdio.h>
#include <lume/assert.h>

namespace devicetree
{
class property_decoder;
} // namespace devicetree

namespace uart
{

namespace internal
{

struct dummy_driver : public null::driver
{
  using config_type = stub_config;

  using null::driver::driver;
  using null::driver::try_select;

  template <typename... Args>
  static ktl::optional<uart::config<dummy_driver>>
  try_match (Args &&...) noexcept
  {
    return ktl::nullopt;
  }

  void
  unparse (FILE *) const
  {
    LX_PANIC ("dummy_driver should never be called");
  }
};

// ktl::visit is not pure-PIC-friendly. hwreg implements a limited version that
// is pure-PIC-friendly and that works for the cases here. Reach in and steal
// that instead of copying the implementation here, since there isn't any
// particularly good "public" place to move it into instead.
using hwreg::internal::visit;

template <typename Driver, typename... Args>
concept matchable_driver = requires (Args &&...args) {
  {
    Driver::try_match (ktl::forward<Args> (args)...)
  } -> ktl::convertible_to<ktl::optional<uart::config<Driver>>>;
};

template <typename Driver, typename... Args>
concept selectable_driver = requires (Args &&...args) {
  {
    Driver::try_select (ktl::forward<Args> (args)...)
  } -> ktl::convertible_to<bool>;
};

} // namespace internal

namespace all
{

// uart::all::with_all_drivers<Template, Args...> instantiates the template
// class Template<Args..., foo::Driver, bar::Driver, ...> for all the drivers
// supported by this kernel build (foo, bar, ...). using a template that takes
// a template template parameter is the only real way (short of macros) to have
// a single list of the supported uart::xyz::Driver implementations.
template <template <class... Drivers> class Template, typename... Args>
using with_all_drivers
    = Template<Args..., null::driver, ns8250::mmio32_driver,
               ns8250::mmio8_driver, ns8250::pxa_driver, dw8250::driver,
#if defined(__aarch64__) || (defined(UART_ALL_DRIVERS) && UART_ALL_DRIVERS)
               pl011::driver,
#endif
#if defined(__x86_64__) || defined(__i386__)                                  \
    || (defined(UART_ALL_DRIVERS) && UART_ALL_DRIVERS)
               ns8250::pio_driver,
#endif
               // this is never used but permits a trailing comma above.
               internal::dummy_driver>;

// The hardware support object underlying whichever kernel_driver type is the
// active variant can be extracted into this type and then used to construct a
// new uart::all::kernel_driver instantiation in a different environment.
//
// The underlying UartDriver types and ktl::variant hold only non-pointer data
// that can be transferred directly from one environment to another, e.g. to
// hand off from early boot code to the kernel.
using driver = with_all_drivers<ktl::variant>;

// this represents the a configuration tagged with a driver from the set of
// available drivers. Helper methods allows us to generate a
// `uart::all::Driver`.
//
// The provided configuration object has the following properties:
//    * `uart_type` alias for the uart driver type.
//    * `config_type` alias for `uart_type::config_type`.
//    * `operator*()` and `operator()->` return reference and pointer to the underlying
//    `config_type` object.
//
// Note: There is no driver `state` being held in this object, just the
// configuration.
template <typename UartDriver = driver> class config
{
public:
  // Returns a `config` object if any supported driver provides a `try_match`
  // static method that can be invoked with the provided arguments `args`.
  // Otherwise `ktl::nullopt` is returned.
  //
  // Note: The matching order is determined by the position in the list of
  // drivers.
  template <typename... Args>
  [[nodiscard]] static ktl::optional<config>
  match (const Args &...args)
  {
    ktl::optional<config> all_configs;

    // Collapse `ktl::optional<T>` to `ktl::optional<config<...., T, ...>`.
    auto to_all_config = []<typename UartType> (
                             const ktl::optional<uart::config<UartType>> &cfg)
        -> ktl::optional<config>
      {
        if (cfg)
          {
            return { *cfg };
          }
        return ktl::nullopt;
      };

    // Turns variant size into a parameter pack and invokes extracts the
    // variant arguments of `UartDriver` and attempts to match each.
    auto try_match_supported_driver
        = [&]<size_t... Is> (ktl::index_sequence<Is...>)
      {
        static_assert (
            (uart::internal::matchable_driver<
                 ktl::variant_alternative_t<Is, UartDriver>, const Args &...>
             && ...));
        // Expand the parameter pack and abuse `ktl::optional` boolean
        // evaluation, leading to chaining matches until the first time a Driver
        // in the list returns a non-nullopt
        // `ktl::optional<uart::config<Driver>>` object.
        ((all_configs = to_all_config (
              ktl::variant_alternative_t<Is, UartDriver>::try_match (args...)))
         || ...);
      };

    try_match_supported_driver (
        ktl::make_index_sequence<ktl::variant_size_v<UartDriver>> ());

    return all_configs;
  }

  // Returns an empty `config` object if any supported driver provides a
  // `try_select` static method that succeeds when invoked with `args`.
  // Otherwise `ktl::nullopt` is returned. this allows separating driver type
  // selection from the actual configuration, or partially filling the
  // configuration.
  //
  // Note: The matching order is determined by the position in the list of the
  // driver.
  template <typename... Args>
  [[nodiscard]] static ktl::optional<config>
  select (const Args &...args)
  {
    ktl::optional<config> all_configs;
    auto try_one
        = [&]<typename SupportedDriver> (ktl::optional<config> &cfg) -> bool
      {
        if (SupportedDriver::try_select (args...))
          {
            cfg = uart::config<SupportedDriver>{};
          }
        return cfg.has_value ();
      };

    // Turns variant size into a parameter pack and invokes extracts the
    // variant arguments of `UartDriver` and attempts to match each.
    auto try_select_supported_driver
        = [&]<size_t... Is> (ktl::index_sequence<Is...>)
      {
        static_assert (
            (uart::internal::selectable_driver<
                 ktl::variant_alternative_t<Is, UartDriver>, const Args &...>
             && ...));
        (try_one.template
         operator()<ktl::variant_alternative_t<Is, UartDriver>> (all_configs)
         || ...);
      };

    try_select_supported_driver (
        ktl::make_index_sequence<ktl::variant_size_v<UartDriver>> ());

    return all_configs;
  }

  config () = default;
  config (const config &) = default;
  config (config &&) noexcept = default;

  // Constructor to obtain configurations from a Uart.
  template <typename Uart>
  explicit (false) config (const uart::config<Uart> &cfg) : m_configs (cfg)
  {
  }

  template <typename Uart>
  explicit config (const Uart &u)
      : m_configs (uart::config<Uart> (u.config ()))
  {
  }

  template <typename Uart,
            template <typename, io_register_type> class IoProvider,
            typename Sync, class IrqProvider>
  explicit config (
      const uart::kernel_driver<Uart, IoProvider, Sync, IrqProvider> &u)
      : m_configs (uart::config<Uart> (u.config ()))
  {
  }

  config &operator= (const config &) = default;
  config &operator= (config &&) noexcept = default;

  template <typename Uart,
            template <typename, io_register_type> class IoProvider,
            typename Sync, class IrqProvider>
  config &
  operator= (
      const uart::kernel_driver<Uart, IoProvider, Sync, IrqProvider> &drv)
  {
    m_configs = uart::config<Uart> (drv.config ());
    return *this;
  }

  template <typename T>
  config &
  operator= (const T &u)
  {
    m_configs = uart::config<T> (u.config ());
    return *this;
  }

  template <typename T>
  config &
  operator= (const uart::config<T> &cfg)
  {
    m_configs = cfg;
    return *this;
  }

  // visitor to access the active configuration object.
  template <typename T>
  void
  visit (T &&visitor)
  {
    internal::visit (ktl::forward<T> (visitor), m_configs);
  }

  template <typename T>
  void
  visit (T &&visitor) const
  {
    internal::visit (ktl::forward<T> (visitor), m_configs);
  }

private:
  template <typename T> struct variant_of;

  template <typename... Args> struct variant_of<ktl::variant<Args...>>
  {
    using type = ktl::variant<uart::config<Args>...>;
  };

  typename variant_of<UartDriver>::type m_configs;
};

template <typename UartDriver = driver>
[[nodiscard]] UartDriver
make_driver (const config<UartDriver> &cfg)
{
  UartDriver drv;
  cfg.visit ([&drv]<typename T> (const T &uart_cfg)
               { drv.template emplace<typename T::uart_type> (*uart_cfg); });
  return drv;
}

template <typename UartDriver = driver>
[[nodiscard]] config<UartDriver>
get_config (const UartDriver &drv)
{
  config<UartDriver> cfg;
  internal::visit ([&cfg] (const auto &d) { cfg = d; }, drv);
  return cfg;
}

// uart::all::kernel_driver is a variant across all the kernel_driver types.
template <template <typename, io_register_type> class IoProvider,
          typename Sync, class IrqProvider = null_irq_provider,
          typename UartDriver = driver>
class kernel_driver
{
public:
  using uart_type = UartDriver;

  // In default-constructed state, it's the null driver.
  kernel_driver () = default;

  // It can be copy-constructed from one of the supported uart::xyz::Driver
  // types to hand off the hardware state from a different instantiation.
  template <typename T> explicit kernel_driver (const T &u) : m_variant (u) {}

  explicit kernel_driver (const uart_type &u) { *this = u; }

  explicit kernel_driver (const config<UartDriver> &cfg)
  {
    cfg.visit (
        [this]<typename ConfigType> (const ConfigType &drv_cfg)
          {
            m_variant
                .template emplace<one_driver<typename ConfigType::uart_type>> (
                    *drv_cfg);
          });
  }

  // Assignment is another way to reinitialize the configuration.
  kernel_driver &
  operator= (const uart_type &u)
  {
    internal::visit (
        [this] (auto &&drv)
          {
            using this_uart = ktl::decay_t<decltype (drv)>;
            m_variant.template emplace<one_driver<this_uart>> (drv);
          },
        u);
    return *this;
  }

  [[nodiscard]] uart::all::config<UartDriver>
  config () const
  {
    uart::all::config<UartDriver> conf;
    visit ([&conf] (const auto &drv) { conf = drv; });
    return conf;
  }

  [[nodiscard]] ktl::optional<mmio_range>
  maybe_mmio_range () const
  {
    ktl::optional<mmio_range> range;
    visit ([&range] (const auto &drv) { range = maybe_mmio_range_of (drv); });
    return range;
  }

  // Write out a string that parse_config() can read back to recreate the
  // driver state. this doesn't preserve the driver state, only the
  // configuration.
  void
  unparse (FILE *out = stdout) const
  {
    visit ([out] (const auto &active) { active.unparse (out); });
  }

  // Apply f to selected driver.
  template <typename T, typename... Args>
  void
  visit (T &&f, Args &&...args)
  {
    internal::visit (variant_visitor<T>{ ktl::forward<T> (f) }, m_variant,
                     ktl::forward<Args> (args)...);
  }

  // Apply f to selected driver.
  template <typename T, typename... Args>
  void
  visit (T &&f, Args &&...args) const
  {
    internal::visit (variant_visitor<T>{ ktl::forward<T> (f) }, m_variant,
                     ktl::forward<Args> (args)...);
  }

  [[nodiscard]] uart_type
  take_uart () &&
  {
    uart_type drv;
    visit ([&drv] (auto &active) { drv = ktl::move (active).take_uart (); });
    // moved-from state.
    m_variant.template emplace<ktl::monostate> ();
    return drv;
  }

  // Returns true if the active `uart::kernel_driver<...>` is backed by
  // `TargetUartDriver`.
  template <typename TargetUartDriver>
  [[nodiscard]] constexpr bool
  holds_alternative () const noexcept
  {
    return ktl::holds_alternative<one_driver<TargetUartDriver>> (m_variant);
  }

  [[nodiscard]] explicit constexpr
  operator bool () const noexcept
  {
    return !(holds_alternative<null::driver> ()
             || holds_alternative<internal::dummy_driver> ()
             || ktl::holds_alternative<ktl::monostate> (m_variant));
  }

private:
  template <class Uart>
  using one_driver = uart::kernel_driver<Uart, IoProvider, Sync, IrqProvider>;

  template <class... Uart>
  using variant_type = ktl::variant<one_driver<Uart>..., ktl::monostate>;

  template <typename T> struct one_driver_variant;

  template <typename... Args> struct one_driver_variant<ktl::variant<Args...>>
  {
    using type = variant_type<Args...>;
  };

  static constexpr ktl::optional<mmio_range>
  maybe_mmio_range_of (const non_mmio_driver auto &) noexcept
  {
    return ktl::nullopt;
  }

  static constexpr ktl::optional<mmio_range>
  maybe_mmio_range_of (const mmio_driver auto &drv) noexcept
  {
    return drv.mmio_range ();
  }

  // The variant_visitor can be called exactly once, so its call operator has
  // only the rvalue overload. When called on the ktl::monostate, it always
  // crashes rather than invoking the delegate object.
  template <typename Delegate> struct variant_visitor
  {
    template <typename T, typename... Args>
    void
    operator() (T &&alternative, Args &&...args) &&
    {
      if constexpr (ktl::is_same_v<ktl::decay_t<T>, ktl::monostate>)
        {
          __builtin_trap ();
        }
      else
        {
          ktl::invoke (ktl::move (delegate), ktl::forward<T> (alternative),
                       ktl::forward<Args> (args)...);
        }
    }

    Delegate delegate;
  };

  typename one_driver_variant<UartDriver>::type m_variant;
};

} // namespace all
} // namespace uart

#endif // LIB_UART_ALL_H
