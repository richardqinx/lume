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
// Embeddable structure guard for detecting memory corruption.
//
// Adapted from Zircon's fbl/canary.h for Lume's freestanding kernel.

#ifndef KBL_CANARY_H
#define KBL_CANARY_H

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace kbl
{

namespace detail
{

static constexpr bool
magic_validate (const char *str)
{
  return str[0] != '\0' && str[1] != '\0' && str[2] != '\0' && str[3] != '\0'
         && str[4] == '\0';
}

} // namespace detail

// Function for generating canary magic values from strings.
static constexpr uint32_t
magic (const char *str)
{
  if (!detail::magic_validate (str))
    {
      return UINT32_MAX;
    }

  uint32_t result = 0;
  for (size_t i = 0; i < 4; ++i)
    {
      result = (result << 8) + str[i];
    }
  return result;
}

// An embeddable structure guard.  To use this, choose a 4-byte guard value.
//
// If the value is ASCII, you can use kbl::magic() to convert it to a 32-bit
// integer.  Note that the string must be exactly 4 bytes, excluding the
// trailing nul byte.  This is checked by a static_assert in canary.  For this
// example, we'll use the guard string "guar".  Add a member of type
// kbl::canary<kbl::magic ("guar")> to the class you'd like to guard.  It will
// automatically initialize itself with the guard value during construction and
// check it during destruction.  You can check the value during the lifetime of
// your object by calling the assert () method.
//
// If the value is not ASCII, you can directly use an integer literal to
// instantiate the class.  The value must be storable in a uint32_t.  For this
// example, use 0x12345678.  UINT32_MAX is reserved for invalid string magic.
// Add a member of type kbl::canary<0x12345678> to the
// class you'd like to guard.  As above, it will be automatically checked on
// destruction and can be manually asserted against.
template <uint32_t magic_value> class canary
{
public:
  static_assert (magic_value < UINT32_MAX,
                 "Invalid canary value, must not be UINT32_MAX");

  constexpr canary () : m_magic (magic_value) {}

  ~canary ()
  {
    assert ();
    m_magic = 0;
  }

  // LX_ASSERT that the value of m_magic is as expected.
  void
  assert () const
  {
    const uint32_t observed_magic = m_magic;
    LX_ASSERT_MSG (m_magic == magic_value,
                   "Invalid canary (expt: %08" PRIx32 ", got: %08" PRIx32
                   ")\n",
                   static_cast<uint32_t> (magic_value), observed_magic);
  }

  // Some places have special handling of bad magic values.  For these cases,
  // simply return whether m_magic is correct, and let them respond
  // appropriately if not.
  [[nodiscard]] bool
  valid () const
  {
    return m_magic == magic_value;
  }

private:
  volatile uint32_t m_magic;
};

} // namespace kbl

#endif // KBL_CANARY_H
