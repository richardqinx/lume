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
// Freestanding C++26 <inplace_vector> subset for the Lume kernel.

#ifndef KTL_INPLACE_VECTOR_H
#define KTL_INPLACE_VECTOR_H

#include <ktl/detail/verbose_abort.h>
#include <ktl/initializer_list.h>
#include <ktl/iterator.h>
#include <ktl/memory.h>
#include <ktl/new.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/new.h>

namespace ktl
{

template <typename T, size_t N>
class inplace_vector
{
public:
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = ktl::reverse_iterator<iterator>;
  using const_reverse_iterator = ktl::reverse_iterator<const_iterator>;

  constexpr inplace_vector () noexcept = default;

  explicit inplace_vector (size_type count)
  {
    if (count > N)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector: capacity exceeded");
      }
    for (size_type i = 0; i < count; ++i)
      {
        unchecked_emplace_back ();
      }
  }

  inplace_vector (size_type count, const T &value)
  {
    if (count > N)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector: capacity exceeded");
      }
    for (size_type i = 0; i < count; ++i)
      {
        unchecked_push_back (value);
      }
  }

  inplace_vector (initializer_list<T> init)
  {
    if (init.size () > N)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector: capacity exceeded");
      }
    for (const T &item : init)
      {
        unchecked_push_back (item);
      }
  }

  inplace_vector (const inplace_vector &other)
  {
    for (size_type i = 0; i < other.m_size; ++i)
      {
        unchecked_push_back (other[i]);
      }
  }

  inplace_vector (inplace_vector &&other) noexcept (
      is_nothrow_move_constructible_v<T>)
  {
    for (size_type i = 0; i < other.m_size; ++i)
      {
        unchecked_push_back (ktl::move (other[i]));
      }
    other.clear ();
  }

  ~inplace_vector () noexcept { clear (); }

  inplace_vector &
  operator= (const inplace_vector &other)
  {
    if (this == &other)
      {
        return *this;
      }
    clear ();
    for (size_type i = 0; i < other.m_size; ++i)
      {
        unchecked_push_back (other[i]);
      }
    return *this;
  }

  inplace_vector &
  operator= (inplace_vector &&other) noexcept (
      is_nothrow_move_constructible_v<T>)
  {
    if (this == &other)
      {
        return *this;
      }
    clear ();
    for (size_type i = 0; i < other.m_size; ++i)
      {
        unchecked_push_back (ktl::move (other[i]));
      }
    other.clear ();
    return *this;
  }

  [[nodiscard]] pointer
  data () noexcept
  {
    return ktl::launder (reinterpret_cast<pointer> (m_storage));
  }

  [[nodiscard]] const_pointer
  data () const noexcept
  {
    return ktl::launder (reinterpret_cast<const_pointer> (m_storage));
  }

  [[nodiscard]] constexpr size_type
  size () const noexcept
  {
    return m_size;
  }

  [[nodiscard]] static constexpr size_type
  max_size () noexcept
  {
    return N;
  }

  [[nodiscard]] static constexpr size_type
  capacity () noexcept
  {
    return N;
  }

  [[nodiscard]] constexpr bool
  empty () const noexcept
  {
    return m_size == 0;
  }

  [[nodiscard]] constexpr bool
  full () const noexcept
  {
    return m_size == N;
  }

  [[nodiscard]] reference
  operator[] (size_type idx) noexcept
  {
    return data ()[idx];
  }

  [[nodiscard]] const_reference
  operator[] (size_type idx) const noexcept
  {
    return data ()[idx];
  }

  [[nodiscard]] reference
  at (size_type idx) noexcept
  {
    if (idx >= m_size)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::at: out of bounds");
      }
    return data ()[idx];
  }

  [[nodiscard]] const_reference
  at (size_type idx) const noexcept
  {
    if (idx >= m_size)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::at: out of bounds");
      }
    return data ()[idx];
  }

  [[nodiscard]] reference
  front () noexcept
  {
    if (m_size == 0)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::front: empty");
      }
    return data ()[0];
  }

  [[nodiscard]] const_reference
  front () const noexcept
  {
    if (m_size == 0)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::front: empty");
      }
    return data ()[0];
  }

  [[nodiscard]] reference
  back () noexcept
  {
    if (m_size == 0)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::back: empty");
      }
    return data ()[m_size - 1];
  }

  [[nodiscard]] const_reference
  back () const noexcept
  {
    if (m_size == 0)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::back: empty");
      }
    return data ()[m_size - 1];
  }

  [[nodiscard]] iterator
  begin () noexcept
  {
    return data ();
  }

  [[nodiscard]] const_iterator
  begin () const noexcept
  {
    return data ();
  }

  [[nodiscard]] const_iterator
  cbegin () const noexcept
  {
    return data ();
  }

  [[nodiscard]] iterator
  end () noexcept
  {
    return data () + m_size;
  }

  [[nodiscard]] const_iterator
  end () const noexcept
  {
    return data () + m_size;
  }

  [[nodiscard]] const_iterator
  cend () const noexcept
  {
    return data () + m_size;
  }

  [[nodiscard]] reverse_iterator
  rbegin () noexcept
  {
    return reverse_iterator (end ());
  }

  [[nodiscard]] const_reverse_iterator
  rbegin () const noexcept
  {
    return const_reverse_iterator (end ());
  }

  [[nodiscard]] reverse_iterator
  rend () noexcept
  {
    return reverse_iterator (begin ());
  }

  [[nodiscard]] const_reverse_iterator
  rend () const noexcept
  {
    return const_reverse_iterator (begin ());
  }

  template <typename... Args>
  reference
  unchecked_emplace_back (Args &&...args)
  {
    pointer slot = slot_ptr (m_size);
    ::new (static_cast<void *> (slot)) T (ktl::forward<Args> (args)...);
    ++m_size;
    return *ktl::launder (slot);
  }

  reference
  unchecked_push_back (const T &value)
  {
    return unchecked_emplace_back (value);
  }

  reference
  unchecked_push_back (T &&value)
  {
    return unchecked_emplace_back (ktl::move (value));
  }

  template <typename... Args>
  [[nodiscard]] pointer
  try_emplace_back (Args &&...args)
  {
    if (m_size == N)
      {
        return nullptr;
      }
    return &unchecked_emplace_back (ktl::forward<Args> (args)...);
  }

  [[nodiscard]] pointer
  try_push_back (const T &value)
  {
    return try_emplace_back (value);
  }

  [[nodiscard]] pointer
  try_push_back (T &&value)
  {
    return try_emplace_back (ktl::move (value));
  }

  template <typename... Args>
  reference
  emplace_back (Args &&...args)
  {
    if (m_size == N)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector: capacity exceeded");
      }
    return unchecked_emplace_back (ktl::forward<Args> (args)...);
  }

  reference
  push_back (const T &value)
  {
    return emplace_back (value);
  }

  reference
  push_back (T &&value)
  {
    return emplace_back (ktl::move (value));
  }

  void
  pop_back () noexcept
  {
    if (m_size == 0)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector::pop_back: empty");
      }
    --m_size;
    ktl::destroy_at (data () + m_size);
  }

  void
  clear () noexcept
  {
    if constexpr (!is_trivially_destructible_v<T>)
      {
        for (size_type i = m_size; i > 0; --i)
          {
            ktl::destroy_at (data () + (i - 1));
          }
      }
    m_size = 0;
  }

  void
  resize (size_type new_size)
  {
    if (new_size > N)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector: capacity exceeded");
      }
    while (m_size > new_size)
      {
        pop_back ();
      }
    while (m_size < new_size)
      {
        unchecked_emplace_back ();
      }
  }

  void
  resize (size_type new_size, const T &value)
  {
    if (new_size > N)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector: capacity exceeded");
      }
    while (m_size > new_size)
      {
        pop_back ();
      }
    while (m_size < new_size)
      {
        unchecked_push_back (value);
      }
  }

  iterator
  erase (const_iterator pos)
  {
    const size_type idx = static_cast<size_type> (pos - data ());
    if (idx >= m_size)
      {
        return end ();
      }
    for (size_type i = idx; i + 1 < m_size; ++i)
      {
        data ()[i] = ktl::move (data ()[i + 1]);
      }
    pop_back ();
    return data () + idx;
  }

  void
  swap (inplace_vector &other)
  {
    if (this == &other)
      {
        return;
      }
    const size_type min_sz = m_size < other.m_size ? m_size : other.m_size;
    for (size_type i = 0; i < min_sz; ++i)
      {
        ktl::swap ((*this)[i], other[i]);
      }
    if (m_size < other.m_size)
      {
        for (size_type i = min_sz; i < other.m_size; ++i)
          {
            unchecked_push_back (ktl::move (other[i]));
          }
        while (other.m_size > min_sz)
          {
            other.pop_back ();
          }
      }
    else if (other.m_size < m_size)
      {
        for (size_type i = min_sz; i < m_size; ++i)
          {
            other.unchecked_push_back (ktl::move ((*this)[i]));
          }
        while (m_size > min_sz)
          {
            pop_back ();
          }
      }
  }

private:
  pointer
  slot_ptr (size_type idx) noexcept
  {
    return reinterpret_cast<pointer> (m_storage + idx * sizeof (T));
  }

  alignas (T) unsigned char m_storage[N * sizeof (T)];
  size_type m_size = 0;
};

template <typename T>
class inplace_vector<T, 0>
{
public:
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = ktl::reverse_iterator<iterator>;
  using const_reverse_iterator = ktl::reverse_iterator<const_iterator>;

  constexpr inplace_vector () noexcept = default;
  [[nodiscard]] constexpr pointer data () noexcept { return nullptr; }
  [[nodiscard]] constexpr const_pointer data () const noexcept { return nullptr; }
  [[nodiscard]] constexpr size_type size () const noexcept { return 0; }
  [[nodiscard]] static constexpr size_type max_size () noexcept { return 0; }
  [[nodiscard]] static constexpr size_type capacity () noexcept { return 0; }
  [[nodiscard]] constexpr bool empty () const noexcept { return true; }
  [[nodiscard]] constexpr bool full () const noexcept { return true; }
  [[nodiscard]] constexpr iterator begin () noexcept { return nullptr; }
  [[nodiscard]] constexpr const_iterator begin () const noexcept { return nullptr; }
  [[nodiscard]] constexpr iterator end () noexcept { return nullptr; }
  [[nodiscard]] constexpr const_iterator end () const noexcept { return nullptr; }
  [[nodiscard]] constexpr const_iterator cbegin () const noexcept { return nullptr; }
  [[nodiscard]] constexpr const_iterator cend () const noexcept { return nullptr; }
  [[nodiscard]] constexpr reverse_iterator rbegin () noexcept
  {
    return reverse_iterator (nullptr);
  }
  [[nodiscard]] constexpr const_reverse_iterator rbegin () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }
  [[nodiscard]] constexpr const_reverse_iterator crbegin () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }
  [[nodiscard]] constexpr reverse_iterator rend () noexcept
  {
    return reverse_iterator (nullptr);
  }
  [[nodiscard]] constexpr const_reverse_iterator rend () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }
  [[nodiscard]] constexpr const_reverse_iterator crend () const noexcept
  {
    return const_reverse_iterator (nullptr);
  }
  [[nodiscard]] constexpr reference operator[] (size_type) noexcept
  {
    return *static_cast<pointer> (nullptr);
  }
  [[nodiscard]] constexpr const_reference operator[] (size_type) const noexcept
  {
    return *static_cast<const_pointer> (nullptr);
  }
  [[nodiscard]] constexpr reference at (size_type) noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::at: empty");
  }
  [[nodiscard]] constexpr const_reference at (size_type) const noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::at: empty");
  }
  [[nodiscard]] constexpr reference front () noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::front: empty");
  }
  [[nodiscard]] constexpr const_reference front () const noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::front: empty");
  }
  [[nodiscard]] constexpr reference back () noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::back: empty");
  }
  [[nodiscard]] constexpr const_reference back () const noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::back: empty");
  }
  template <typename... Args>
  [[nodiscard]] constexpr pointer try_emplace_back (Args &&...) noexcept
  {
    return nullptr;
  }
  [[nodiscard]] constexpr pointer try_push_back (const T &) noexcept
  {
    return nullptr;
  }
  [[nodiscard]] constexpr pointer try_push_back (T &&) noexcept
  {
    return nullptr;
  }
  template <typename... Args>
  constexpr reference emplace_back (Args &&...)
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>: capacity exceeded");
  }
  constexpr reference push_back (const T &value)
  {
    return emplace_back (value);
  }
  constexpr reference push_back (T &&value)
  {
    return emplace_back (ktl::move (value));
  }
  constexpr void pop_back () noexcept
  {
    detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>::pop_back: empty");
  }
  constexpr void resize (size_type new_size)
  {
    if (new_size != 0)
      {
        detail::__ktl_verbose_abort ("ktl::inplace_vector<T, 0>: capacity exceeded");
      }
  }
  constexpr void clear () noexcept {}
  constexpr void swap (inplace_vector &) noexcept {}
};

template <typename T, size_t N>
[[nodiscard]] bool
operator== (const inplace_vector<T, N> &lhs, const inplace_vector<T, N> &rhs)
{
  if (lhs.size () != rhs.size ())
    {
      return false;
    }
  for (size_t i = 0; i < lhs.size (); ++i)
    {
      if (!(lhs[i] == rhs[i]))
        {
          return false;
        }
    }
  return true;
}

template <typename T, size_t N>
[[nodiscard]] bool
operator!= (const inplace_vector<T, N> &lhs, const inplace_vector<T, N> &rhs)
{
  return !(lhs == rhs);
}

template <typename T, size_t N>
[[nodiscard]] bool
operator< (const inplace_vector<T, N> &lhs, const inplace_vector<T, N> &rhs)
{
  const size_t n = lhs.size () < rhs.size () ? lhs.size () : rhs.size ();
  for (size_t i = 0; i < n; ++i)
    {
      if (lhs[i] < rhs[i])
        {
          return true;
        }
      if (rhs[i] < lhs[i])
        {
          return false;
        }
    }
  return lhs.size () < rhs.size ();
}

template <typename T, size_t N>
[[nodiscard]] bool
operator<= (const inplace_vector<T, N> &lhs, const inplace_vector<T, N> &rhs)
{
  return !(rhs < lhs);
}

template <typename T, size_t N>
[[nodiscard]] bool
operator> (const inplace_vector<T, N> &lhs, const inplace_vector<T, N> &rhs)
{
  return rhs < lhs;
}

template <typename T, size_t N>
[[nodiscard]] bool
operator>= (const inplace_vector<T, N> &lhs, const inplace_vector<T, N> &rhs)
{
  return !(lhs < rhs);
}

} // namespace ktl

#endif // KTL_INPLACE_VECTOR_H
