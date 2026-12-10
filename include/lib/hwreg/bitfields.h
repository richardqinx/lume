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
 * Adapted from Fuchsia Zircon's hwreg/bitfields.h (BSD-style license).
 */
// Type-safe hardware register bitfield definitions.

#ifndef HWREG_BITFIELDS_H
#define HWREG_BITFIELDS_H

#include <lib/hwreg/internal.h>
#include <ktl/type_traits.h>
#include <limits.h>
#include <lume/assert.h>
#include <stdint.h>

namespace hwreg
{

// Tag passed as the 3rd template argument of register_base to enable print ()
// and for_each_field (). Tag that can be passed as the third template
// parameter for register_base to enable the pretty-printing interfaces on a
// register.
struct enable_printer;

// Staging copy of a hardware register holding its value and byte offset.
//
// Example:
//   class aux_ctrl : public hwreg::register_base<aux_ctrl, uint32_t>
//   {
//   public:
//     static hwreg::register_addr<aux_ctrl> get () { return {0x64010}; }
//     DEF_BIT (31, enabled);
//     DEF_FIELD (24, 20, message_size);
//     DEF_RSVDZ_FIELD (19, 16);
//   };
//
//   // Read-modify-write (undeclared bits preserved, RsvdZ bits zeroed):
//   aux_ctrl::get ().read_from (&io).set_enabled (1).write_to (&io);
//
//   // Write without reading first:
//   aux_ctrl::get ().from_value (0).set_message_size (8).write_to (&io);
//
// register_base is a staging value, not a live reference to the hardware.
// Read-modify-write preserves bits not declared by DEF_FIELD, DEF_BIT, or
// their reserved-zero variants. GCC and Clang optimize away staging objects.
//
// Field ranges match Intel's high:low inclusive notation:
//   23:0 data M value  ->  DEF_FIELD (23, 0, data_m_value)
// DEF_UNSHIFTED_FIELD keeps field bits in their register positions instead
// of shifting them down; getters and setters still mask other fields.
// DEF_ENUM_FIELD associates an enum type with a field, for example:
//
//   enum class link_state { CONNECTED, DISCONNECTED, DISABLED };
//   DEF_ENUM_FIELD (link_state, 8, 5, port_link_state);
//
// Access can be fluent, or staged to inspect and modify multiple fields:
//   auto reg = aux_ctrl::get ().read_from (&io);
//   uint32_t old_size = reg.message_size ();
//   reg.set_message_size (old_size + 1).set_enabled (1).write_to (&io);
//
// Templated register classes must explicitly redeclare `using self_type = ...;`
// so the DEF_* macros can resolve `self_type::value_type`. For example:
//   template <unsigned int N>
//   struct templated_reg
//       : hwreg::register_base<templated_reg<N>, uint32_t>
//   {
//     using self_type = templated_reg<N>;
//     DEF_FIELD (N, 0, lower);
//   };
//
// DEF_COND_* macros select layouts at compile time. Each enabled layout must
// have non-overlapping fields; distinct layouts may overlap or reuse names.
// Conditional DEF_*_SUBFIELD/SUBBIT macros also require an unambiguous
// self_type in the containing class. An instance of register_base represents a
// staging copy of a register, which can be written to the register itself. It
// knows the register's address and stores a value for the register.
//
// Normal usage is to create classes that derive from register_base and provide
// methods for accessing bitfields of the register. register_base does not
// provide a constructor because constructors are not inherited by derived
// classes by default, and we don't want the derived classes to have to declare
// constructors.
//
// Any bits not declared using DEF_FIELD/DEF_BIT/DEF_RSVDZ_FIELD/DEF_RSVDZ_BIT
// will be automatically preserved across RMW operations.
template <class DerivedType, class IntType, class PrinterState = void>
class register_base
{
  static_assert (internal::is_supported_int<IntType>::value,
                 "unsupported register access width");
  static_assert (ktl::is_same_v<PrinterState, void>
                     || ktl::is_same_v<PrinterState, enable_printer>,
                 "unsupported printer state");

public:
  using self_type = DerivedType;
  using value_type = IntType;
  using printer_enabled = ktl::is_same<PrinterState, enable_printer>;

  [[nodiscard]] constexpr uint32_t
  reg_addr () const noexcept
  {
    return m_reg_addr;
  }

  constexpr void
  set_reg_addr (uint32_t addr) noexcept
  {
    m_reg_addr = addr;
  }

  [[nodiscard]] constexpr value_type
  reg_value () const noexcept
  {
    return m_reg_value;
  }

  [[nodiscard]] constexpr value_type *
  reg_value_ptr () noexcept
  {
    return &m_reg_value;
  }

  [[nodiscard]] constexpr const value_type *
  reg_value_ptr () const noexcept
  {
    return &m_reg_value;
  }

  constexpr self_type &
  set_reg_value (IntType value) noexcept
  {
    m_reg_value = value;
    return *static_cast<self_type *> (this);
  }

  template <typename T>
  self_type &
  read_from (T *reg_io)
  {
    internal::visit (
        [this] (auto &&io)
          { m_reg_value = io.template read<value_type> (m_reg_addr); },
        *reg_io);
    return *static_cast<self_type *> (this);
  }

  template <typename T>
  self_type &
  write_to (T *reg_io)
  {
    internal::visit (
        [this] (auto &&io)
          {
            io.write (
                static_cast<IntType> (m_reg_value & ~m_params.rsvdz_mask),
                m_reg_addr);
          },
        *reg_io);
    return *static_cast<self_type *> (this);
  }

  // Invokes print_fn(const char* buf) once for each field, including each
  // rsvdz field, and one extra time if there are any undefined bits set. The
  // callback argument must not be accessed after the callback returns. The
  // callback will be called once for each field with a null-terminated string
  // describing the name and contents of the field.
  //
  // Printed fields will look like: "field_name[26:8]: 0x00123 (291)" The
  // undefined bits message will look like: "unknown set bits: 0x00301000"
  //
  // WARNING: this will substantially increase code size and stack usage at the
  // call site. https://fxbug.dev/42147424 tracks investigation to improve this.
  //
  // Example use:
  // reg.print([](const char* arg) { printf("%s\n", arg); });
  template <typename F>
  void
  print (F print_fn) const
  {
    static_assert (printer_enabled::value,
                   "Pass hwreg::enable_printer to register_base to enable");
    internal::print_register (print_fn, m_params.printer.fields.data (),
                              m_params.printer.num_fields, m_reg_value,
                              m_params.fields_mask, sizeof (value_type));
  }

  // Equivalent to print([](const char* arg) { printf("%s\n", arg); });
  void
  print () const
  {
    static_assert (printer_enabled::value,
                   "Pass hwreg::enable_printer to register_base to enable");
    internal::print_register_printf (
        m_params.printer.fields.data (), m_params.printer.num_fields,
        m_reg_value, m_params.fields_mask, sizeof (value_type));
  }

  // Invoke callback(name, value, high_bit, low_bit) for each declared field.
  // Values are shifted down to bit zero; reserved-zero fields have a null
  // name. Requires enable_printer, just like print().
  template <typename FieldCallback>
  constexpr void
  for_each_field (FieldCallback callback) const
  {
    static_assert (printer_enabled::value,
                   "Pass hwreg::enable_printer to register_base to enable");
    static_assert (ktl::is_invocable_v<FieldCallback, const char *, value_type,
                                       uint32_t, uint32_t>);
    for (size_t i = 0; i < m_params.printer.num_fields; ++i)
      {
        const internal::field_printer &fp = m_params.printer.fields[i];
        value_type mask = static_cast<value_type> (
            internal::compute_mask<value_type> (fp.bit_high_incl ()
                                                - fp.bit_low () + 1)
            << fp.bit_low ());
        value_type val
            = static_cast<value_type> ((m_reg_value & mask) >> fp.bit_low ());
        callback ((mask & rsvdz_mask ()) == mask ? nullptr : fp.name (), val,
                  fp.bit_high_incl (), fp.bit_low ());
      }
  }

  [[nodiscard]] constexpr IntType
  fields_mask () const noexcept
  {
    return m_params.fields_mask;
  }

  [[nodiscard]] constexpr IntType
  rsvdz_mask () const noexcept
  {
    return m_params.rsvdz_mask;
  }

protected:
  constexpr internal::field_parameters<printer_enabled::value, value_type> &
  params () noexcept
  {
    return m_params;
  }

private:
  internal::field_parameters<printer_enabled::value, value_type> m_params{};
  value_type m_reg_value = 0;
  uint32_t m_reg_addr = 0;
};

// An instance of register_addr represents a typed register address: It knows
// the address of the register (within the MMIO address space) and the type of
// its contents, RegType. RegType represents the register's bitfields. RegType
// should be a subclass of register_base.
template <class RegType> class register_addr
{
public:
  static_assert (
      ktl::is_base_of_v<register_base<RegType, typename RegType::value_type>,
                        RegType>
          || ktl::is_base_of_v<
              register_base<RegType, typename RegType::value_type,
                            enable_printer>,
              RegType>,
      "register_addr requires a subclass of hwreg::register_base");

  constexpr register_addr (uint32_t reg_addr) noexcept : m_reg_addr (reg_addr)
  {
  }

  // Instantiate a register_base using the value of the register read from
  // MMIO.
  template <typename T>
  RegType
  read_from (T *reg_io) const
  {
    RegType reg;
    reg.set_reg_addr (m_reg_addr);
    reg.read_from (reg_io);
    return reg;
  }

  [[nodiscard]] constexpr RegType
  from_value (typename RegType::value_type value) const noexcept
  {
    RegType reg;
    reg.set_reg_addr (m_reg_addr);
    reg.set_reg_value (value);
    return reg;
  }

  [[nodiscard]] constexpr uint32_t
  addr () const noexcept
  {
    return m_reg_addr;
  }

private:
  const uint32_t m_reg_addr;
};

template <class IntType> class bitfield_ref
{
public:
  constexpr bitfield_ref (IntType *value_ptr, uint32_t bit_high_incl,
                          uint32_t bit_low) noexcept
      : m_value_ptr (value_ptr), m_shift (bit_low),
        m_mask (internal::compute_mask<IntType> (bit_high_incl - bit_low + 1))
  {
  }

  constexpr bitfield_ref (IntType *value_ptr, uint32_t bit_high_incl,
                          uint32_t bit_low, bool /*unshifted*/) noexcept
      : m_value_ptr (value_ptr), m_shift (0),
        m_mask (static_cast<IntType> (
            internal::compute_mask<IntType> (bit_high_incl - bit_low + 1)
            << bit_low))
  {
  }

  [[nodiscard]] constexpr IntType
  get () const noexcept
  {
    return static_cast<IntType> ((*m_value_ptr >> m_shift) & m_mask);
  }

  constexpr void
  set (IntType field_val) noexcept
  {
    static_assert (!ktl::is_const_v<IntType>);
    LX_DEBUG_ASSERT ((field_val & ~m_mask) == 0);
    auto masked = static_cast<IntType> (*m_value_ptr & ~(m_mask << m_shift));
    *m_value_ptr = static_cast<IntType> (masked | (field_val << m_shift));
  }

private:
  IntType *const m_value_ptr;
  const uint32_t m_shift;
  const IntType m_mask;
};

} // namespace hwreg

// Declares inclusive bitfield [BIT_HIGH:BIT_LOW] generating `NAME () const`
// and `set_NAME (val)`. DEF_COND_* variants compile away when COND is false
// and allow reusing NAME across mutually exclusive layouts.
#define DEF_FIELD(BIT_HIGH, BIT_LOW, NAME)                                    \
  DEF_COND_FIELD (BIT_HIGH, BIT_LOW, NAME, true)

#define DEF_COND_FIELD(BIT_HIGH, BIT_LOW, NAME, COND)                         \
  static_assert ((BIT_HIGH) >= (BIT_LOW), "upper bit goes before lower bit"); \
  static_assert ((BIT_HIGH)                                                   \
                     < sizeof (typename self_type::value_type) * CHAR_BIT,    \
                 "upper bit is out of range");                                \
  [[no_unique_address]] struct                                                \
  {                                                                           \
    struct NAME##_marker                                                      \
    {                                                                         \
    };                                                                        \
    [[no_unique_address]] hwreg::internal::field<self_type, NAME##_marker,    \
                                                 (COND)> field;               \
  } HWREG_INTERNAL_MEMBER_NAME (NAME)                                         \
      = { { &this->params (), #NAME, (BIT_HIGH), (BIT_LOW) } };               \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr typename self_type::value_type NAME () const noexcept             \
  {                                                                           \
    return hwreg::bitfield_ref<const typename self_type::value_type> (        \
               this->reg_value_ptr (), (BIT_HIGH), (BIT_LOW))                 \
        .get ();                                                              \
  }                                                                           \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr self_type &set_##NAME (                                           \
      typename self_type::value_type val) noexcept                            \
  {                                                                           \
    hwreg::bitfield_ref<typename self_type::value_type> (                     \
        this->reg_value_ptr (), (BIT_HIGH), (BIT_LOW))                        \
        .set (val);                                                           \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

// Declares an unshifted bitfield whose values are already positioned at
// [BIT_HIGH:BIT_LOW] (overlapping bits are masked without shifting).
#define DEF_UNSHIFTED_FIELD(BIT_HIGH, BIT_LOW, NAME)                          \
  DEF_COND_UNSHIFTED_FIELD (BIT_HIGH, BIT_LOW, NAME, true)

#define DEF_COND_UNSHIFTED_FIELD(BIT_HIGH, BIT_LOW, NAME, COND)               \
  static_assert ((BIT_HIGH) >= (BIT_LOW), "upper bit goes before lower bit"); \
  static_assert ((BIT_HIGH)                                                   \
                     < sizeof (typename self_type::value_type) * CHAR_BIT,    \
                 "upper bit is out of range");                                \
  [[no_unique_address]] struct                                                \
  {                                                                           \
    struct NAME##_marker                                                      \
    {                                                                         \
    };                                                                        \
    [[no_unique_address]] hwreg::internal::field<self_type, NAME##_marker,    \
                                                 (COND)> field;               \
  } HWREG_INTERNAL_MEMBER_NAME (NAME)                                         \
      = { { &this->params (), #NAME, (BIT_HIGH), (BIT_LOW) } };               \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr typename self_type::value_type NAME () const noexcept             \
  {                                                                           \
    return hwreg::bitfield_ref<const typename self_type::value_type> (        \
               this->reg_value_ptr (), (BIT_HIGH), (BIT_LOW), true)           \
        .get ();                                                              \
  }                                                                           \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr self_type &set_##NAME (                                           \
      typename self_type::value_type val) noexcept                            \
  {                                                                           \
    hwreg::bitfield_ref<typename self_type::value_type> (                     \
        this->reg_value_ptr (), (BIT_HIGH), (BIT_LOW), true)                  \
        .set (val);                                                           \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

// Declares a bitfield typed as ENUM_TYPE.
#define DEF_ENUM_FIELD(ENUM_TYPE, BIT_HIGH, BIT_LOW, NAME)                    \
  DEF_COND_ENUM_FIELD (ENUM_TYPE, BIT_HIGH, BIT_LOW, NAME, true)

#define DEF_COND_ENUM_FIELD(ENUM_TYPE, BIT_HIGH, BIT_LOW, NAME, COND)         \
  static_assert ((BIT_HIGH) >= (BIT_LOW), "upper bit goes before lower bit"); \
  static_assert ((BIT_HIGH)                                                   \
                     < sizeof (typename self_type::value_type) * CHAR_BIT,    \
                 "upper bit is out of range");                                \
  static_assert (ktl::is_enum_v<ENUM_TYPE>, "field type is not an enum");     \
  [[no_unique_address]] struct                                                \
  {                                                                           \
    struct NAME##_marker                                                      \
    {                                                                         \
    };                                                                        \
    [[no_unique_address]] hwreg::internal::field<self_type, NAME##_marker,    \
                                                 (COND)> field;               \
  } HWREG_INTERNAL_MEMBER_NAME (NAME)                                         \
      = { { &this->params (), #NAME, (BIT_HIGH), (BIT_LOW) } };               \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr ENUM_TYPE NAME () const noexcept                                  \
  {                                                                           \
    return static_cast<ENUM_TYPE> (                                           \
        hwreg::bitfield_ref<const typename self_type::value_type> (           \
            this->reg_value_ptr (), (BIT_HIGH), (BIT_LOW))                    \
            .get ());                                                         \
  }                                                                           \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr self_type &set_##NAME (ENUM_TYPE val) noexcept                    \
  {                                                                           \
    hwreg::bitfield_ref<typename self_type::value_type> (                     \
        this->reg_value_ptr (), (BIT_HIGH), (BIT_LOW))                        \
        .set (static_cast<typename self_type::value_type> (val));             \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#define DEF_BIT(BIT, NAME) DEF_COND_BIT (BIT, NAME, true)
#define DEF_COND_BIT(BIT, NAME, COND) DEF_COND_FIELD (BIT, BIT, NAME, COND)

// Declares reserved-zero bits that are automatically cleared on write_to ().
#define DEF_RSVDZ_FIELD(BIT_HIGH, BIT_LOW)                                    \
  DEF_COND_RSVDZ_FIELD (BIT_HIGH, BIT_LOW, true)

#define DEF_COND_RSVDZ_FIELD(BIT_HIGH, BIT_LOW, COND)                         \
  static_assert ((BIT_HIGH) >= (BIT_LOW), "upper bit goes before lower bit"); \
  static_assert ((BIT_HIGH)                                                   \
                     < sizeof (typename self_type::value_type) * CHAR_BIT,    \
                 "upper bit is out of range");                                \
  [[no_unique_address]] struct                                                \
  {                                                                           \
    struct rsvdz_marker                                                       \
    {                                                                         \
    };                                                                        \
    [[no_unique_address]] hwreg::internal::rsvdz_field<                       \
        self_type, rsvdz_marker, (COND)> field;                               \
  } HWREG_INTERNAL_MEMBER_NAME (rsvdz)                                        \
      = { { &this->params (), (BIT_HIGH), (BIT_LOW) } }

#define DEF_RSVDZ_BIT(BIT) DEF_COND_RSVDZ_BIT (BIT, true)
#define DEF_COND_RSVDZ_BIT(BIT, COND) DEF_COND_RSVDZ_FIELD (BIT, BIT, COND)

// Declares bitfield accessors on an arbitrary integer member FIELD (for plain
// structs that do not derive from register_base).
#define DEF_SUBFIELD(FIELD, BIT_HIGH, BIT_LOW, NAME)                          \
  HWREG_INTERNAL_CHECK_SUBFIELD (FIELD, BIT_HIGH, BIT_LOW)                    \
  constexpr typename ktl::remove_reference_t<decltype (FIELD)> NAME ()        \
      const noexcept                                                          \
  {                                                                           \
    return hwreg::bitfield_ref<                                               \
               const typename ktl::remove_reference_t<decltype (FIELD)>> (    \
               &(FIELD), (BIT_HIGH), (BIT_LOW))                               \
        .get ();                                                              \
  }                                                                           \
  constexpr auto &set_##NAME (                                                \
      typename ktl::remove_reference_t<decltype (FIELD)> val) noexcept        \
  {                                                                           \
    hwreg::bitfield_ref<typename ktl::remove_reference_t<decltype (FIELD)>> ( \
        &(FIELD), (BIT_HIGH), (BIT_LOW))                                      \
        .set (val);                                                           \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#define DEF_COND_SUBFIELD(FIELD, BIT_HIGH, BIT_LOW, NAME, COND)               \
  HWREG_INTERNAL_CHECK_SUBFIELD (FIELD, BIT_HIGH, BIT_LOW)                    \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr ktl::remove_reference_t<decltype (FIELD)> NAME () const noexcept  \
  {                                                                           \
    return hwreg::bitfield_ref<                                               \
               const ktl::remove_reference_t<decltype (FIELD)>> (             \
               &(FIELD), (BIT_HIGH), (BIT_LOW))                               \
        .get ();                                                              \
  }                                                                           \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr self_type &set_##NAME (                                           \
      ktl::remove_reference_t<decltype (FIELD)> val) noexcept                 \
  {                                                                           \
    hwreg::bitfield_ref<ktl::remove_reference_t<decltype (FIELD)>> (          \
        &(FIELD), (BIT_HIGH), (BIT_LOW))                                      \
        .set (val);                                                           \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#define DEF_SUBBIT(FIELD, BIT, NAME) DEF_SUBFIELD (FIELD, BIT, BIT, NAME)
#define DEF_COND_SUBBIT(FIELD, BIT, NAME, COND)                               \
  DEF_COND_SUBFIELD (FIELD, BIT, BIT, NAME, COND)

#define DEF_UNSHIFTED_SUBFIELD(FIELD, BIT_HIGH, BIT_LOW, NAME)                \
  HWREG_INTERNAL_CHECK_SUBFIELD (FIELD, BIT_HIGH, BIT_LOW)                    \
  constexpr typename ktl::remove_reference_t<decltype (FIELD)> NAME ()        \
      const noexcept                                                          \
  {                                                                           \
    return hwreg::bitfield_ref<                                               \
               const typename ktl::remove_reference_t<decltype (FIELD)>> (    \
               &(FIELD), (BIT_HIGH), (BIT_LOW), true)                         \
        .get ();                                                              \
  }                                                                           \
  constexpr auto &set_##NAME (                                                \
      typename ktl::remove_reference_t<decltype (FIELD)> val) noexcept        \
  {                                                                           \
    hwreg::bitfield_ref<typename ktl::remove_reference_t<decltype (FIELD)>> ( \
        &(FIELD), (BIT_HIGH), (BIT_LOW), true)                                \
        .set (val);                                                           \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#define DEF_COND_UNSHIFTED_SUBFIELD(FIELD, BIT_HIGH, BIT_LOW, NAME, COND)     \
  HWREG_INTERNAL_CHECK_SUBFIELD (FIELD, BIT_HIGH, BIT_LOW)                    \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr ktl::remove_reference_t<decltype (FIELD)> NAME () const noexcept  \
  {                                                                           \
    return hwreg::bitfield_ref<                                               \
               const ktl::remove_reference_t<decltype (FIELD)>> (             \
               &(FIELD), (BIT_HIGH), (BIT_LOW), true)                         \
        .get ();                                                              \
  }                                                                           \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr self_type &set_##NAME (                                           \
      ktl::remove_reference_t<decltype (FIELD)> val) noexcept                 \
  {                                                                           \
    hwreg::bitfield_ref<ktl::remove_reference_t<decltype (FIELD)>> (          \
        &(FIELD), (BIT_HIGH), (BIT_LOW), true)                                \
        .set (val);                                                           \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#define DEF_ENUM_SUBFIELD(FIELD, ENUM_TYPE, BIT_HIGH, BIT_LOW, NAME)          \
  HWREG_INTERNAL_CHECK_SUBFIELD (FIELD, BIT_HIGH, BIT_LOW)                    \
  static_assert (ktl::is_enum_v<ENUM_TYPE>, "ENUM_TYPE is not an enum");      \
  constexpr ENUM_TYPE NAME () const noexcept                                  \
  {                                                                           \
    return static_cast<ENUM_TYPE> (                                           \
        hwreg::bitfield_ref<                                                  \
            const typename ktl::remove_reference_t<decltype (FIELD)>> (       \
            &(FIELD), (BIT_HIGH), (BIT_LOW))                                  \
            .get ());                                                         \
  }                                                                           \
  constexpr auto &set_##NAME (ENUM_TYPE val) noexcept                         \
  {                                                                           \
    hwreg::bitfield_ref<typename ktl::remove_reference_t<decltype (FIELD)>> ( \
        &(FIELD), (BIT_HIGH), (BIT_LOW))                                      \
        .set (                                                                \
            static_cast<typename ktl::remove_reference_t<decltype (FIELD)>> ( \
                val));                                                        \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#define DEF_COND_ENUM_SUBFIELD(FIELD, ENUM_TYPE, BIT_HIGH, BIT_LOW, NAME,     \
                               COND)                                          \
  HWREG_INTERNAL_CHECK_SUBFIELD (FIELD, BIT_HIGH, BIT_LOW)                    \
  static_assert (ktl::is_enum_v<ENUM_TYPE>, "ENUM_TYPE is not an enum");      \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr ENUM_TYPE NAME () const noexcept                                  \
  {                                                                           \
    return static_cast<ENUM_TYPE> (                                           \
        hwreg::bitfield_ref<                                                  \
            const ktl::remove_reference_t<decltype (FIELD)>> (                \
            &(FIELD), (BIT_HIGH), (BIT_LOW))                                  \
            .get ());                                                         \
  }                                                                           \
  template <                                                                  \
      bool Cond = (COND),                                                     \
      ktl::enable_if_t<hwreg::internal::unexpanded_pred_v<Cond, __LINE__>,    \
                       bool> = true>                                          \
  constexpr self_type &set_##NAME (ENUM_TYPE val) noexcept                    \
  {                                                                           \
    hwreg::bitfield_ref<ktl::remove_reference_t<decltype (FIELD)>> (          \
        &(FIELD), (BIT_HIGH), (BIT_LOW))                                      \
        .set (static_cast<ktl::remove_reference_t<decltype (FIELD)>> (val));  \
    return *this;                                                             \
  }                                                                           \
  static_assert (true)

#endif // HWREG_BITFIELDS_H
