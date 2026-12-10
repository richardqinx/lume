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
 * Adapted from Fuchsia Zircon's lib/uart/chars-from.h (BSD-style license).
 */
// Forward-iterable byte view with optional LF -> CRLF translation.

#ifndef LIB_UART_CHARS_FROM_H
#define LIB_UART_CHARS_FROM_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/iterator.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>

namespace uart
{

// Container/view wrapper, turns a container or view of Char-like into a view
// (forward-iterable only) of Char. Container::value_type is converted to
// OutChar. if NewlineToCrLf is true, then '\n' elements read as '\r' followed
// by '\n'.
template <typename Container, typename OutChar = uint8_t,
          bool NewlineToCrLf = true>
class chars_from
{
public:
  using value_type = OutChar;

  class iterator
  {
  public:
    using difference_type = ptrdiff_t;
    using value_type = OutChar;
    using pointer = value_type *;
    using reference = value_type &;
    using iterator_category = ktl::input_iterator_tag;

    iterator () = default;
    iterator (const iterator &) = default;
    iterator (iterator &&) noexcept = default;
    iterator &operator= (const iterator &) = default;
    iterator &operator= (iterator &&) noexcept = default;

    template <typename T>
    explicit iterator (T &&it) noexcept : m_it (ktl::forward<T> (it))
    {
    }

    [[nodiscard]] bool
    operator== (const iterator &other) const noexcept
    {
      return other.m_it == m_it && other.m_pending_lf == m_pending_lf;
    }

    [[nodiscard]] bool
    operator!= (const iterator &other) const noexcept
    {
      return !(*this == other);
    }

    iterator
    operator++ (int) noexcept
    {
      iterator old = *this;
      ++(*this);
      return old;
    }

    iterator &
    operator++ () noexcept
    {
      if (NewlineToCrLf && !m_pending_lf && *m_it == '\n')
        {
          // Advance past the synthesized '\r' but not past the real '\n'.
          m_pending_lf = true;
        }
      else
        {
          if constexpr (NewlineToCrLf)
            {
              LX_DEBUG_ASSERT (!m_pending_lf || *m_it == '\n');
              m_pending_lf = false;
            }
          ++m_it;
        }
      return *this;
    }

    [[nodiscard]] value_type
    operator* () const noexcept
    {
      value_type c = static_cast<value_type> (*m_it);
      if constexpr (NewlineToCrLf)
        {
          if (!m_pending_lf && c == '\n')
            {
              return value_type{ '\r' };
            }
        }
      return c;
    }

  private:
    using base_iterator
        = decltype (ktl::begin (ktl::declval<const Container &> ()));
    using in_char = ktl::decay_t<decltype (*ktl::declval<base_iterator> ())>;
    static_assert (ktl::is_convertible_v<in_char, value_type>,
                   "uart::chars_from requires convertible element type");

    base_iterator m_it{};
    bool m_pending_lf = false;
  };

  using const_iterator = iterator;

  explicit chars_from (const Container &container) noexcept
      : m_container (container)
  {
  }

  [[nodiscard]] iterator
  begin () const noexcept
  {
    return iterator (ktl::begin (m_container));
  }

  [[nodiscard]] iterator
  end () const noexcept
  {
    return iterator (ktl::end (m_container));
  }

private:
  const Container &m_container;
};

} // namespace uart

#endif // LIB_UART_CHARS_FROM_H
