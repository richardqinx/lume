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
// Freestanding C++23 unique_ptr subset for the Lume kernel.
//
// Note: global-allocating `make_unique` is intentionally omitted to uphold
// Lume's policy against implicit heap allocations (see <lume/new.h>).

#ifndef KTL_UNIQUE_PTR_H
#define KTL_UNIQUE_PTR_H

#include <ktl/memory.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <linux/types.h>

namespace ktl
{

using nullptr_t = decltype (nullptr);

namespace detail
{

template <typename T, typename Deleter, typename = void>
struct unique_ptr_pointer
{
  using type = T *;
};

template <typename T, typename Deleter>
struct unique_ptr_pointer<
    T, Deleter, void_t<typename remove_reference_t<Deleter>::pointer>>
{
  using type = typename remove_reference_t<Deleter>::pointer;
};

} // namespace detail

template <typename T, typename Deleter = default_delete<T>>
class unique_ptr
{
public:
  using element_type = T;
  using deleter_type = Deleter;
  using pointer = typename detail::unique_ptr_pointer<T, Deleter>::type;

  constexpr unique_ptr () noexcept
    requires (!is_pointer_v<Deleter> && is_default_constructible_v<Deleter>)
      : m_ptr (), m_deleter ()
  {
  }

  constexpr unique_ptr (nullptr_t) noexcept
    requires (!is_pointer_v<Deleter> && is_default_constructible_v<Deleter>)
      : m_ptr (), m_deleter ()
  {
  }

  constexpr explicit unique_ptr (pointer ptr) noexcept
    requires (!is_pointer_v<Deleter> && is_default_constructible_v<Deleter>)
      : m_ptr (ptr), m_deleter ()
  {
  }

  constexpr unique_ptr (
      pointer ptr,
      conditional_t<is_lvalue_reference_v<Deleter>, Deleter,
                    const Deleter &> deleter) noexcept
    requires (is_lvalue_reference_v<Deleter> || is_copy_constructible_v<Deleter>)
      : m_ptr (ptr), m_deleter (deleter)
  {
  }

  constexpr unique_ptr (pointer ptr,
                        remove_reference_t<Deleter> &&deleter) noexcept
    requires (!is_lvalue_reference_v<Deleter>
              && is_move_constructible_v<Deleter>)
      : m_ptr (ptr), m_deleter (ktl::move (deleter))
  {
  }

  constexpr unique_ptr (unique_ptr &&other) noexcept
      : m_ptr (other.release ()),
        m_deleter (ktl::forward<Deleter> (other.m_deleter))
  {
  }

  template <typename U, typename E>
    requires (!is_array_v<U>
              && is_convertible_v<typename unique_ptr<U, E>::pointer, pointer>
              && is_constructible_v<Deleter, E &&>)
  constexpr unique_ptr (unique_ptr<U, E> &&other) noexcept
      : m_ptr (other.release ()),
        m_deleter (ktl::forward<E> (other.get_deleter ()))
  {
  }

  unique_ptr (const unique_ptr &) = delete;
  unique_ptr &operator= (const unique_ptr &) = delete;

  constexpr ~unique_ptr () noexcept { reset (); }

  constexpr unique_ptr &
  operator= (unique_ptr &&other) noexcept
  {
    if (this != &other)
      {
        reset (other.release ());
        m_deleter = ktl::forward<Deleter> (other.m_deleter);
      }
    return *this;
  }

  template <typename U, typename E>
    requires (!is_array_v<U>
              && is_convertible_v<typename unique_ptr<U, E>::pointer, pointer>
              && is_assignable_v<Deleter &, E &&>)
  constexpr unique_ptr &
  operator= (unique_ptr<U, E> &&other) noexcept
  {
    reset (other.release ());
    m_deleter = ktl::forward<E> (other.get_deleter ());
    return *this;
  }

  constexpr unique_ptr &
  operator= (nullptr_t) noexcept
  {
    reset ();
    return *this;
  }

  [[nodiscard]] constexpr pointer
  get () const noexcept
  {
    return m_ptr;
  }

  [[nodiscard]] constexpr Deleter &
  get_deleter () noexcept
  {
    return m_deleter;
  }

  [[nodiscard]] constexpr const Deleter &
  get_deleter () const noexcept
  {
    return m_deleter;
  }

  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_ptr != nullptr;
  }

  [[nodiscard]] constexpr add_lvalue_reference_t<T>
  operator* () const noexcept
  {
    return *m_ptr;
  }

  [[nodiscard]] constexpr pointer
  operator-> () const noexcept
  {
    return m_ptr;
  }

  [[nodiscard]] constexpr pointer
  release () noexcept
  {
    pointer old = m_ptr;
    m_ptr = pointer{};
    return old;
  }

  constexpr void
  reset (pointer ptr = pointer{}) noexcept
  {
    pointer old = m_ptr;
    m_ptr = ptr;
    if (old != nullptr)
      {
        m_deleter (old);
      }
  }

  constexpr void
  swap (unique_ptr &other) noexcept
  {
    ktl::swap (m_ptr, other.m_ptr);
    ktl::swap (m_deleter, other.m_deleter);
  }

private:
  pointer m_ptr;
  [[no_unique_address]] Deleter m_deleter;
};

template <typename T, typename Deleter>
class unique_ptr<T[], Deleter>
{
public:
  using element_type = T;
  using deleter_type = Deleter;
  using pointer = typename detail::unique_ptr_pointer<T, Deleter>::type;

  constexpr unique_ptr () noexcept
    requires (!is_pointer_v<Deleter> && is_default_constructible_v<Deleter>)
      : m_ptr (), m_deleter ()
  {
  }

  constexpr unique_ptr (nullptr_t) noexcept
    requires (!is_pointer_v<Deleter> && is_default_constructible_v<Deleter>)
      : m_ptr (), m_deleter ()
  {
  }

  constexpr explicit unique_ptr (pointer ptr) noexcept
    requires (!is_pointer_v<Deleter> && is_default_constructible_v<Deleter>)
      : m_ptr (ptr), m_deleter ()
  {
  }

  constexpr unique_ptr (pointer ptr, const Deleter &deleter) noexcept
    requires (!is_reference_v<Deleter> && is_copy_constructible_v<Deleter>)
      : m_ptr (ptr), m_deleter (deleter)
  {
  }

  constexpr unique_ptr (pointer ptr, Deleter &&deleter) noexcept
    requires (!is_reference_v<Deleter> && is_move_constructible_v<Deleter>)
      : m_ptr (ptr), m_deleter (ktl::move (deleter))
  {
  }

  constexpr unique_ptr (unique_ptr &&other) noexcept
      : m_ptr (other.release ()),
        m_deleter (ktl::forward<Deleter> (other.m_deleter))
  {
  }

  unique_ptr (const unique_ptr &) = delete;
  unique_ptr &operator= (const unique_ptr &) = delete;

  constexpr ~unique_ptr () noexcept { reset (); }

  constexpr unique_ptr &
  operator= (unique_ptr &&other) noexcept
  {
    if (this != &other)
      {
        reset (other.release ());
        m_deleter = ktl::forward<Deleter> (other.m_deleter);
      }
    return *this;
  }

  constexpr unique_ptr &
  operator= (nullptr_t) noexcept
  {
    reset ();
    return *this;
  }

  [[nodiscard]] constexpr pointer
  get () const noexcept
  {
    return m_ptr;
  }

  [[nodiscard]] constexpr Deleter &
  get_deleter () noexcept
  {
    return m_deleter;
  }

  [[nodiscard]] constexpr const Deleter &
  get_deleter () const noexcept
  {
    return m_deleter;
  }

  [[nodiscard]] constexpr explicit
  operator bool () const noexcept
  {
    return m_ptr != nullptr;
  }

  [[nodiscard]] constexpr T &
  operator[] (size_t idx) const noexcept
  {
    return m_ptr[idx];
  }

  [[nodiscard]] constexpr pointer
  release () noexcept
  {
    pointer old = m_ptr;
    m_ptr = pointer{};
    return old;
  }

  constexpr void
  reset (pointer ptr = pointer{}) noexcept
  {
    pointer old = m_ptr;
    m_ptr = ptr;
    if (old != nullptr)
      {
        m_deleter (old);
      }
  }

  constexpr void
  swap (unique_ptr &other) noexcept
  {
    ktl::swap (m_ptr, other.m_ptr);
    ktl::swap (m_deleter, other.m_deleter);
  }

private:
  pointer m_ptr;
  [[no_unique_address]] Deleter m_deleter;
};

template <typename T1, typename D1, typename T2, typename D2>
[[nodiscard]] constexpr bool
operator== (const unique_ptr<T1, D1> &lhs,
            const unique_ptr<T2, D2> &rhs) noexcept
{
  return lhs.get () == rhs.get ();
}

template <typename T1, typename D1, typename T2, typename D2>
[[nodiscard]] constexpr bool
operator!= (const unique_ptr<T1, D1> &lhs,
            const unique_ptr<T2, D2> &rhs) noexcept
{
  return lhs.get () != rhs.get ();
}

template <typename T, typename D>
[[nodiscard]] constexpr bool
operator== (const unique_ptr<T, D> &ptr, nullptr_t) noexcept
{
  return !ptr;
}

template <typename T, typename D>
[[nodiscard]] constexpr bool
operator== (nullptr_t, const unique_ptr<T, D> &ptr) noexcept
{
  return !ptr;
}

template <typename T, typename D>
[[nodiscard]] constexpr bool
operator!= (const unique_ptr<T, D> &ptr, nullptr_t) noexcept
{
  return static_cast<bool> (ptr);
}

template <typename T, typename D>
[[nodiscard]] constexpr bool
operator!= (nullptr_t, const unique_ptr<T, D> &ptr) noexcept
{
  return static_cast<bool> (ptr);
}

} // namespace ktl

#endif // KTL_UNIQUE_PTR_H
