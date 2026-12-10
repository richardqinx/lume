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
 * Adapted from Fuchsia Zircon's hwreg/internal.h (BSD-style license).
 */
// Internal helpers for type-safe hardware register bitfields.

#ifndef HWREG_INTERNAL_H
#define HWREG_INTERNAL_H

#include <inttypes.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <ktl/variant.h>
#include <limits.h>
#include <lume/assert.h>
#include <stdint.h>
#include <stdio.h>

#define HWREG_INTERNAL_PASTE_IMPL(a, b) a##b
#define HWREG_INTERNAL_PASTE(a, b) HWREG_INTERNAL_PASTE_IMPL (a, b)
#define HWREG_INTERNAL_MEMBER_NAME(NAME)                                      \
  HWREG_INTERNAL_PASTE (m_field_, HWREG_INTERNAL_PASTE (NAME##_, __LINE__))

#define HWREG_INTERNAL_CHECK_SUBFIELD(FIELD, BIT_HIGH, BIT_LOW)               \
  static_assert (                                                             \
      hwreg::internal::is_supported_int<                                      \
          typename ktl::remove_reference_t<decltype (FIELD)>>::value,         \
      #FIELD " has unsupported type");                                        \
  static_assert ((BIT_HIGH) >= (BIT_LOW), "upper bit goes before lower bit"); \
  static_assert ((BIT_HIGH) < sizeof (decltype (FIELD)) * CHAR_BIT,           \
                 "upper bit is out of range");

namespace hwreg
{

struct enable_printer;

namespace internal
{

template <typename T> struct is_supported_int : ktl::false_type
{
};

template <> struct is_supported_int<uint8_t> : ktl::true_type
{
};

template <> struct is_supported_int<uint16_t> : ktl::true_type
{
};

template <> struct is_supported_int<uint32_t> : ktl::true_type
{
};

template <> struct is_supported_int<uint64_t> : ktl::true_type
{
};

template <class IntType>
constexpr IntType
compute_mask (uint32_t num_bits) noexcept
{
  if (num_bits == sizeof (IntType) * CHAR_BIT)
    {
      return static_cast<IntType> (~0ULL);
    }
  return static_cast<IntType> ((static_cast<IntType> (1) << num_bits) - 1);
}

// Given a predicate, generates a unique predicate to be used in enable_if_t,
// such that unique template signatures are generated.
//
// this allows generating conditional fields.
template <bool Pred, int Id> inline constexpr bool unexpanded_pred_v = Pred;

class field_printer
{
public:
  constexpr field_printer () noexcept
      : m_name (nullptr), m_bit_high_incl (0), m_bit_low (0)
  {
  }
  constexpr field_printer (const char *name, uint32_t bit_high_incl,
                           uint32_t bit_low) noexcept
      : m_name (name), m_bit_high_incl (bit_high_incl), m_bit_low (bit_low)
  {
  }

  // Prints the field name, and the result of extracting the field from |value|
  // in hex (with a left-padding of zeroes to a length matching the maximum
  // number of nibbles needed to represent any value the field could take).
  void print (uint64_t value, char *buf, size_t len) const;

  [[nodiscard]] constexpr const char *
  name () const noexcept
  {
    return m_name;
  }

  [[nodiscard]] constexpr uint32_t
  bit_high_incl () const noexcept
  {
    return m_bit_high_incl;
  }

  [[nodiscard]] constexpr uint32_t
  bit_low () const noexcept
  {
    return m_bit_low;
  }

private:
  const char *m_name;
  uint32_t m_bit_high_incl;
  uint32_t m_bit_low;
};

// Structure used to reduce the storage cost of the pretty-printing features if
// they are not enabled.
template <bool Enabled, typename IntType> struct field_printer_list
{
  constexpr void
  append_field (const char * /*name*/, uint32_t /*bit_high_incl*/,
                uint32_t /*bit_low*/) noexcept
  {
  }
};

template <typename IntType> struct field_printer_list<true, IntType>
{
  // These two members are used for implementing the print() function above.
  // They will typically be optimized away if print() is not used.
  ktl::array<field_printer, sizeof (IntType) * CHAR_BIT> fields{};
  size_t num_fields = 0;

  constexpr void
  append_field (const char *name, uint32_t bit_high_incl,
                uint32_t bit_low) noexcept
  {
    LX_DEBUG_ASSERT (num_fields < fields.size ());
    fields[num_fields++] = field_printer (name, bit_high_incl, bit_low);
  }
};

template <bool PrinterEnabled, typename ValueType> struct field_parameters
{
  ValueType rsvdz_mask = 0;
  ValueType fields_mask = 0;

  [[no_unique_address]] field_printer_list<PrinterEnabled, ValueType> printer;
};

// Used to record information about a field at construction time. this enables
// checking for overlapping fields and pretty-printing. The UnusedMarker
// argument is to give each Field member its own type. this, combined with
// [[no_unique_address]], allows the compiler to use no storage for the Field
// members.
template <class RegType, typename UnusedMarker, bool Enabled> class field
{
  using int_type = typename RegType::value_type;

public:
  constexpr field (
      field_parameters<RegType::printer_enabled::value, int_type> *reg,
      const char *name, uint32_t bit_high_incl, uint32_t bit_low) noexcept
  {
    if constexpr (Enabled)
      {
        int_type mask = static_cast<int_type> (
            compute_mask<int_type> (bit_high_incl - bit_low + 1) << bit_low);
        // Check for overlapping bit ranges
        LX_DEBUG_ASSERT ((reg->fields_mask & mask) == 0ULL);
        reg->fields_mask = static_cast<int_type> (reg->fields_mask | mask);
        reg->printer.append_field (name, bit_high_incl, bit_low);
      }
  }
};

// Used to record information about reserved-zero fields at construction time.
// this enables auto-zeroing of reserved-zero fields on register write.
// Represents a field that must be zeroed on write. The UnusedMarker argument
// is to give each rsvdz_field member its own type. this, combined with
// [[no_unique_address]], allows the compiler to use no storage for the
// rsvdz_field members.
template <class RegType, typename UnusedMarker, bool Enabled>
class rsvdz_field : public field<RegType, UnusedMarker, Enabled>
{
  using int_type = typename RegType::value_type;

public:
  constexpr rsvdz_field (
      field_parameters<RegType::printer_enabled::value, int_type> *reg,
      uint32_t bit_high_incl, uint32_t bit_low) noexcept
      : field<RegType, UnusedMarker, Enabled> (reg, "RsvdZ", bit_high_incl,
                                               bit_low)
  {
    if constexpr (Enabled)
      {
        int_type mask = static_cast<int_type> (
            compute_mask<int_type> (bit_high_incl - bit_low + 1) << bit_low);
        reg->rsvdz_mask = static_cast<int_type> (reg->rsvdz_mask | mask);
      }
  }
};

// Implementation for register_base::print, see the documentation there.
// |reg_value| is the current value of the register.
// |fields_mask| is a bitmask with a bit set for each bit that has been defined
// in the register.
template <typename F>
void
print_register (F print_fn, const field_printer fields[], size_t num_fields,
                uint64_t reg_value, uint64_t fields_mask,
                int register_width_bytes)
{
  char buf[128];
  for (size_t i = 0; i < num_fields; ++i)
    {
      fields[i].print (reg_value, buf, sizeof (buf));
      print_fn (buf);
    }

  // Check if any unknown bits are set, and if so let the caller know
  uint64_t val = reg_value & ~fields_mask;
  if (val != 0)
    {
      int pad_len = (register_width_bytes > 0 && register_width_bytes <= 8)
                        ? (register_width_bytes * CHAR_BIT) / 4
                        : 16;
      snprintf (buf, sizeof (buf), "unknown set bits: 0x%0*" PRIx64, pad_len,
                val);
      buf[sizeof (buf) - 1] = 0;
      print_fn (buf);
    }
}

void print_register_printf (const field_printer fields[], size_t num_fields,
                            uint64_t reg_value, uint64_t fields_mask,
                            int register_width_bytes);

// A limited visitation helper, originally used to avoid standard-library
// implementations with constexpr function-pointer tables that are awkward for
// pure position-independent boot code. It handles no return value and
// only one variant operand; other arguments are perfectly forwarded.
//
// A non-variant operand is passed through directly. Nested variants are
// visited recursively until the selected alternative is not a variant.
template <typename T> inline constexpr bool is_variant_v = false;

template <typename... Variants>
inline constexpr bool is_variant_v<ktl::variant<Variants...>> = true;

// forward declaration.
template <typename F, typename V, typename... A, size_t... I>
constexpr void visit_each (F &&f, V &&v, A &&...args,
                           ktl::index_sequence<I...>);

template <typename F, typename V, typename... A>
constexpr void
visit (F &&f, V &&v, A &&...args)
{
  if constexpr (is_variant_v<ktl::decay_t<V>>)
    {
      constexpr auto n = ktl::variant_size_v<ktl::decay_t<V>>;
      visit_each (ktl::forward<F> (f), ktl::forward<V> (v),
                  ktl::forward<A> (args)..., ktl::make_index_sequence<n> ());
    }
  else
    {
      ktl::forward<F> (f) (ktl::forward<V> (v), ktl::forward<A> (args)...);
    }
}

// Helper template for visit, needed so it can use a fold expression across the
// variant indices. forward the remaining arguments to a visit call using the
// selected variant.
template <typename F, typename V, typename... A, size_t... I>
constexpr void
visit_each (F &&f, V &&v, A &&...args, ktl::index_sequence<I...>)
{
  static_assert (sizeof...(I) == ktl::variant_size_v<ktl::decay_t<V>>);
  [[maybe_unused]] bool visited_one
      = ((v.index () == I
              // Exactly one of these visit calls will be evaluated.
              ? (visit (ktl::forward<F> (f), ktl::get<I> (ktl::forward<V> (v)),
                        ktl::forward<A> (args)...),
                 true)
              : false)
         || ...);
  LX_DEBUG_ASSERT (visited_one);
}

// this is used in the implementation of hwreg::atomic_array<MemoryOrder>::io.
template <typename ElementType, ktl::memory_order MemoryOrder>
class atomic_array_io_ref
{
public:
  atomic_array_io_ref (const atomic_array_io_ref &) = default;

  explicit atomic_array_io_ref (ElementType &ref) noexcept : m_ref (ref) {}

  atomic_array_io_ref &
  operator= (ElementType value) noexcept
  {
    m_ref.store (value, MemoryOrder);
    return *this;
  }

  explicit
  operator ElementType () const noexcept
  {
    return m_ref.load (MemoryOrder);
  }

  ElementType
  fetch_add (ElementType n) noexcept
  {
    return m_ref.fetch_add (n, MemoryOrder);
  }

  ElementType
  fetch_sub (ElementType n) noexcept
  {
    return m_ref.fetch_sub (n, MemoryOrder);
  }

  ElementType
  fetch_and (ElementType bits) noexcept
  {
    return m_ref.fetch_and (bits, MemoryOrder);
  }

  ElementType
  fetch_or (ElementType bits) noexcept
  {
    return m_ref.fetch_or (bits, MemoryOrder);
  }

  ElementType
  fetch_xor (ElementType bits) noexcept
  {
    return m_ref.fetch_xor (bits, MemoryOrder);
  }

private:
  ktl::atomic_ref<ElementType> m_ref;
};

} // namespace internal

} // namespace hwreg

#endif // HWREG_INTERNAL_H
