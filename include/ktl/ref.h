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
// Freestanding C++23 <functional> reference wrappers for the Lume kernel.

#ifndef KTL_REF_H
#define KTL_REF_H

#include <ktl/functional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

namespace ktl
{

template <typename T>
class reference_wrapper
{
public:
  using type = T;

  constexpr reference_wrapper (T &value) noexcept
      : pointer_ (__builtin_addressof (value))
  {
  }
  reference_wrapper (T &&) = delete;

  constexpr reference_wrapper (const reference_wrapper &) noexcept = default;
  constexpr reference_wrapper &operator= (const reference_wrapper &) noexcept = default;

  [[nodiscard]] constexpr operator T & () const noexcept { return *pointer_; }
  [[nodiscard]] constexpr T &get () const noexcept { return *pointer_; }

  template <typename... Args>
  constexpr decltype (ktl::invoke (declval<T &> (), declval<Args> ()...))
  operator() (Args &&...args) const
      noexcept (noexcept (ktl::invoke (*pointer_,
                                       ktl::forward<Args> (args)...)))
  {
    return ktl::invoke (*pointer_, ktl::forward<Args> (args)...);
  }

private:
  T *pointer_;
};

template <typename T>
[[nodiscard]] constexpr reference_wrapper<T> ref (T &value) noexcept
{
  return reference_wrapper<T> (value);
}

template <typename T>
[[nodiscard]] constexpr reference_wrapper<T>
ref (reference_wrapper<T> value) noexcept
{
  return value;
}

template <typename T>
void ref (const T &&) = delete;

template <typename T>
[[nodiscard]] constexpr reference_wrapper<const T> cref (const T &value) noexcept
{
  return reference_wrapper<const T> (value);
}

template <typename T>
[[nodiscard]] constexpr reference_wrapper<const T>
cref (reference_wrapper<T> value) noexcept
{
  return reference_wrapper<const T> (value.get ());
}

template <typename T>
void cref (const T &&) = delete;

} // namespace ktl

#endif // KTL_REF_H
