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
// Freestanding C++23 <memory> subset for the Lume kernel.

#ifndef KTL_MEMORY_H
#define KTL_MEMORY_H

#include <ktl/iterator.h>
#include <ktl/new.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/new.h>

namespace ktl
{

// Align a pointer into the supplied storage range.  As with std::align,
// alignment is required to be a valid implementation alignment and `space`
// describes the number of bytes available from `ptr` onward.
[[nodiscard]] inline void *align (size_t alignment, size_t size, void *&ptr,
                                  size_t &space) noexcept
{
  const uintptr_t address = reinterpret_cast<uintptr_t> (ptr);
  const uintptr_t aligned
      = (address + alignment - 1) & ~(alignment - 1);
  const size_t adjustment = static_cast<size_t> (aligned - address);

  if (adjustment > space || size > space - adjustment)
    return nullptr;

  ptr = reinterpret_cast<void *> (aligned);
  space -= adjustment + size;
  return ptr;
}

template <size_t Alignment, typename T>
[[nodiscard]] constexpr T *assume_aligned (T *pointer) noexcept
{
  return static_cast<T *> (__builtin_assume_aligned (pointer, Alignment));
}

template <typename T>
[[nodiscard]] constexpr T *addressof (T &value) noexcept
{
  return __builtin_addressof (value);
}

template <typename T>
[[nodiscard]] constexpr T *to_address (T *pointer) noexcept
{
  return pointer;
}

template <typename Pointer>
[[nodiscard]] constexpr auto to_address (const Pointer &pointer) noexcept
    -> decltype (ktl::to_address (pointer.operator-> ()))
{
  return ktl::to_address (pointer.operator-> ());
}

template <typename T>
struct pointer_traits;

template <typename T>
struct pointer_traits<T *>
{
  using pointer = T *;
  using element_type = T;
  using difference_type = ptrdiff_t;

  template <typename U>
  using rebind = U *;

  [[nodiscard]] static constexpr pointer pointer_to (element_type &value) noexcept
  {
    return ktl::addressof (value);
  }
};

template <typename Pointer>
struct pointer_traits
{
  using pointer = Pointer;
  using element_type = typename Pointer::element_type;
  using difference_type = typename Pointer::difference_type;

  template <typename U>
  using rebind = typename Pointer::template rebind<U>;

  [[nodiscard]] static constexpr pointer pointer_to (element_type &value)
      noexcept(noexcept (Pointer::pointer_to (value)))
  {
    return Pointer::pointer_to (value);
  }
};

template <typename T>
struct default_delete
{
  constexpr default_delete () noexcept = default;

  template <typename U>
  constexpr default_delete (const default_delete<U> &) noexcept
  {
  }

  constexpr void operator() (T *pointer) const noexcept
  {
    delete pointer;
  }
};

template <typename T>
struct default_delete<T[]>
{
  constexpr default_delete () noexcept = default;

  template <typename U>
  constexpr default_delete (const default_delete<U[]> &) noexcept
  {
  }

  constexpr void operator() (T *pointer) const noexcept
  {
    delete[] pointer;
  }
};

template <typename T, typename... Args>
  requires (!is_array_v<T>)
[[nodiscard]] constexpr T *construct_at (T *location, Args &&...args)
    noexcept (is_nothrow_constructible_v<T, Args...>)
{
  return ::new (static_cast<void *> (location)) T (
      ktl::forward<Args> (args)...);
}

template <typename T>
  requires (!is_array_v<T>)
constexpr void destroy_at (T *location) noexcept
{
  location->~T ();
}

template <typename ForwardIterator>
constexpr void destroy (ForwardIterator first, ForwardIterator last) noexcept
{
  for (; first != last; ++first)
    ktl::destroy_at (ktl::addressof (*first));
}

template <typename ForwardIterator, typename Size>
constexpr ForwardIterator destroy_n (ForwardIterator first, Size count) noexcept
{
  for (Size i = 0; i < count; ++i, ++first)
    ktl::destroy_at (ktl::addressof (*first));
  return first;
}

namespace detail
{

template <typename T>
  requires (!is_array_v<T>)
[[nodiscard]] constexpr T *value_construct_at (T *location)
    noexcept (is_nothrow_constructible_v<T>)
{
  return ::new (static_cast<void *> (location)) T ();
}

} // namespace detail

template <typename ForwardIterator, typename InputIterator>
constexpr ForwardIterator
uninitialized_copy (InputIterator first, InputIterator last,
                    ForwardIterator result)
{
  for (; first != last; ++first, ++result)
    ktl::construct_at (ktl::addressof (*result), *first);
  return result;
}

template <typename InputIterator, typename Size, typename ForwardIterator>
constexpr ForwardIterator
uninitialized_copy_n (InputIterator first, Size count, ForwardIterator result)
{
  for (Size i = 0; i < count; ++i, ++first, ++result)
    ktl::construct_at (ktl::addressof (*result), *first);
  return result;
}

template <typename ForwardIterator>
constexpr void
uninitialized_default_construct (ForwardIterator first, ForwardIterator last)
{
  for (; first != last; ++first)
    ktl::construct_at (ktl::addressof (*first));
}

template <typename ForwardIterator, typename Size>
constexpr ForwardIterator
uninitialized_default_construct_n (ForwardIterator first, Size count)
{
  for (Size i = 0; i < count; ++i, ++first)
    ktl::construct_at (ktl::addressof (*first));
  return first;
}

template <typename ForwardIterator, typename T>
constexpr void
uninitialized_fill (ForwardIterator first, ForwardIterator last,
                    const T &value)
{
  for (; first != last; ++first)
    ktl::construct_at (ktl::addressof (*first), value);
}

template <typename ForwardIterator, typename Size, typename T>
constexpr ForwardIterator
uninitialized_fill_n (ForwardIterator first, Size count, const T &value)
{
  for (Size i = 0; i < count; ++i, ++first)
    ktl::construct_at (ktl::addressof (*first), value);
  return first;
}

template <typename ForwardIterator, typename InputIterator>
constexpr ForwardIterator
uninitialized_move (InputIterator first, InputIterator last,
                    ForwardIterator result)
{
  for (; first != last; ++first, ++result)
    ktl::construct_at (ktl::addressof (*result), ktl::move (*first));
  return result;
}

template <typename InputIterator, typename Size, typename ForwardIterator>
constexpr ForwardIterator
uninitialized_move_n (InputIterator first, Size count, ForwardIterator result)
{
  for (Size i = 0; i < count; ++i, ++first, ++result)
    ktl::construct_at (ktl::addressof (*result), ktl::move (*first));
  return result;
}

template <typename ForwardIterator>
constexpr void
uninitialized_value_construct (ForwardIterator first, ForwardIterator last)
{
  for (; first != last; ++first)
    detail::value_construct_at (ktl::addressof (*first));
}

template <typename ForwardIterator, typename Size>
constexpr ForwardIterator
uninitialized_value_construct_n (ForwardIterator first, Size count)
{
  for (Size i = 0; i < count; ++i, ++first)
    detail::value_construct_at (ktl::addressof (*first));
  return first;
}

} // namespace ktl

#endif // KTL_MEMORY_H
