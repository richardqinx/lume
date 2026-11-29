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

#ifndef KBL_RING_BUFFER_H
#define KBL_RING_BUFFER_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <lume/new.h>

namespace kbl
{

// ring_buffer is a statically-allocated, typed ring buffer container.  This
// container is not thread safe.
template <typename T, uint32_t N> class ring_buffer
{
  static_assert (N > 0, "ring_buffer requires at least one element");

public:
  constexpr ring_buffer () = default;
  ~ring_buffer () { clear (); }

  ring_buffer (const ring_buffer &) = delete;
  ring_buffer &operator= (const ring_buffer &) = delete;
  ring_buffer (ring_buffer &&) = delete;
  ring_buffer &operator= (ring_buffer &&) = delete;

  uint32_t
  size () const
  {
    return m_size;
  }

  static constexpr uint32_t
  capacity ()
  {
    return N;
  }

  bool
  empty () const
  {
    return m_size == 0;
  }

  bool
  full () const
  {
    return m_size == N;
  }

  // It is illegal to call front on an empty ring_buffer.
  T &
  front ()
  {
    LX_DEBUG_ASSERT (m_size != 0);
    return *get_index (m_head);
  }

  const T &
  front () const
  {
    LX_DEBUG_ASSERT (m_size != 0);
    return *get_index (m_head);
  }

  // It is illegal to call back on an empty ring_buffer.
  T &
  back ()
  {
    LX_DEBUG_ASSERT (m_size != 0);
    return *get_index (previous (m_tail));
  }

  const T &
  back () const
  {
    LX_DEBUG_ASSERT (m_size != 0);
    return *get_index (previous (m_tail));
  }

  // It is illegal to call pop on an empty ring_buffer.
  void
  pop ()
  {
    LX_DEBUG_ASSERT (m_size != 0);

    get_index (m_head)->~T ();

    m_head = next (m_head);
    --m_size;
  }

  // It is illegal to call push on a full ring_buffer.
  void
  push (T obj)
  {
    LX_DEBUG_ASSERT (m_size < N);

    ::new (slot_storage (m_tail)) T (ktl::move (obj));

    m_tail = next (m_tail);
    ++m_size;
  }

  // It is illegal to call emplace on a full ring_buffer.
  template <typename... Args>
  void
  emplace (Args &&...args)
  {
    LX_DEBUG_ASSERT (m_size < N);

    ::new (slot_storage (m_tail)) T (ktl::forward<Args> (args)...);

    m_tail = next (m_tail);
    ++m_size;
  }

  // Remove all elements in the ring_buffer.
  void
  clear ()
  {
    // We only need to explicitly destruct elements if they aren't trivially
    // destructible.
    if constexpr (!ktl::is_trivially_destructible_v<T>)
      {
        while (!empty ())
          {
            pop ();
          }
      }
    m_head = m_tail = m_size = 0;
  }

private:
  void *
  slot_storage (uint32_t index)
  {
    return m_data + (static_cast<size_t> (index) * sizeof (T));
  }

  T *
  get_index (uint32_t index)
  {
    return __builtin_launder (reinterpret_cast<T *> (slot_storage (index)));
  }

  const T *
  get_index (uint32_t index) const
  {
    return __builtin_launder (reinterpret_cast<const T *> (
        m_data + (static_cast<size_t> (index) * sizeof (T))));
  }

  static inline uint32_t
  previous (uint32_t index)
  {
    return (index == 0) ? (N - 1) : (index - 1);
  }

  static inline uint32_t
  next (uint32_t index)
  {
    return (index == (N - 1)) ? 0 : (index + 1);
  }

  alignas (alignof (T)) uint8_t m_data[sizeof (T) * N];

  // m_head is the index offset to the oldest element in the buffer.
  uint32_t m_head = 0;
  // m_tail is the index offset to the empty slot where the next element
  // should be inserted.
  uint32_t m_tail = 0;
  uint32_t m_size = 0;
};

} // namespace kbl

#endif // KBL_RING_BUFFER_H
