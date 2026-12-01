/*
 * Lume Kernel
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Richard Qin
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef KTL_DETAIL_REVERSE_ITERATOR_H
#define KTL_DETAIL_REVERSE_ITERATOR_H

#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl::detail
{

template <typename Iterator>
class reverse_iterator
{
public:
  using iterator_type = Iterator;
  using reference = decltype (*declval<Iterator &> ());

  constexpr reverse_iterator () = default;
  constexpr explicit reverse_iterator (Iterator iterator) : current_ (iterator) {}

  [[nodiscard]] constexpr Iterator base () const { return current_; }

  [[nodiscard]] constexpr reference operator* () const
  {
    Iterator iterator = current_;
    return *--iterator;
  }

  [[nodiscard]] constexpr auto operator-> () const
  {
    Iterator iterator = current_;
    --iterator;
    return iterator;
  }

  constexpr reverse_iterator &operator++ ()
  {
    --current_;
    return *this;
  }

  constexpr reverse_iterator operator++ (int)
  {
    reverse_iterator copy = *this;
    --current_;
    return copy;
  }

  constexpr reverse_iterator &operator-- ()
  {
    ++current_;
    return *this;
  }

  constexpr reverse_iterator operator-- (int)
  {
    reverse_iterator copy = *this;
    ++current_;
    return copy;
  }

  constexpr reverse_iterator &operator+= (ptrdiff_t distance)
  {
    current_ -= distance;
    return *this;
  }

  constexpr reverse_iterator &operator-= (ptrdiff_t distance)
  {
    current_ += distance;
    return *this;
  }

  [[nodiscard]] constexpr reverse_iterator
  operator+ (ptrdiff_t distance) const
  {
    reverse_iterator copy = *this;
    copy += distance;
    return copy;
  }

  [[nodiscard]] constexpr reverse_iterator
  operator- (ptrdiff_t distance) const
  {
    reverse_iterator copy = *this;
    copy -= distance;
    return copy;
  }

  [[nodiscard]] constexpr reference
  operator[] (ptrdiff_t distance) const
  {
    return *(*this + distance);
  }

  friend constexpr bool operator== (const reverse_iterator &,
                                    const reverse_iterator &) = default;

  [[nodiscard]] friend constexpr ptrdiff_t
  operator- (const reverse_iterator &lhs, const reverse_iterator &rhs)
  {
    return rhs.current_ - lhs.current_;
  }

  [[nodiscard]] friend constexpr bool
  operator< (const reverse_iterator &lhs, const reverse_iterator &rhs)
  {
    return rhs.current_ < lhs.current_;
  }

  [[nodiscard]] friend constexpr bool
  operator> (const reverse_iterator &lhs, const reverse_iterator &rhs)
  {
    return rhs < lhs;
  }

  [[nodiscard]] friend constexpr bool
  operator<= (const reverse_iterator &lhs, const reverse_iterator &rhs)
  {
    return !(rhs < lhs);
  }

  [[nodiscard]] friend constexpr bool
  operator>= (const reverse_iterator &lhs, const reverse_iterator &rhs)
  {
    return !(lhs < rhs);
  }

private:
  Iterator current_{};
};

} // namespace ktl::detail

#endif // KTL_DETAIL_REVERSE_ITERATOR_H
