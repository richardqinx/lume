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

#ifndef KTL_DETAIL_RANGES_CORE_H
#define KTL_DETAIL_RANGES_CORE_H

#include <ktl/iterator.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

namespace ktl::ranges
{

template <typename R>
concept range = requires (R &range) {
  ktl::begin (range);
  ktl::end (range);
};

template <typename R>
concept sized_range = range<R> && requires (R &range) {
  ktl::size (range);
};

template <typename R>
concept contiguous_range
    = sized_range<R>
      && ktl::is_pointer_v<decltype (ktl::data (ktl::declval<R &> ()))>;

template <typename T>
inline constexpr bool enable_borrowed_range = false;

template <typename R>
concept borrowed_range
    = range<R>
      && (ktl::is_lvalue_reference_v<R>
          || enable_borrowed_range<ktl::remove_cvref_t<R>>);

template <range R>
using iterator_t = decltype (ktl::begin (ktl::declval<R &> ()));

template <range R>
using sentinel_t = decltype (ktl::end (ktl::declval<R &> ()));

template <range R>
using range_reference_t = decltype (*ktl::declval<iterator_t<R> &> ());

template <range R>
using range_value_t = ktl::remove_cvref_t<range_reference_t<R>>;

template <typename Iter, typename Sent = Iter>
class subrange
{
public:
  using iterator = Iter;
  using sentinel = Sent;

  constexpr subrange () = default;

  constexpr subrange (Iter first, Sent last)
      : m_begin (ktl::move (first)), m_end (ktl::move (last))
  {
  }

  [[nodiscard]] constexpr Iter begin () const { return m_begin; }
  [[nodiscard]] constexpr Sent end () const { return m_end; }
  [[nodiscard]] constexpr bool empty () const { return m_begin == m_end; }

  [[nodiscard]] constexpr size_t size () const
    requires requires (Iter i, Sent s) { s - i; }
  {
    return static_cast<size_t> (m_end - m_begin);
  }

  [[nodiscard]] constexpr decltype (auto) front () const { return *m_begin; }

  [[nodiscard]] constexpr decltype (auto) operator[] (size_t index) const
    requires requires (Iter i, size_t n) { i[n]; }
  {
    return m_begin[index];
  }

private:
  Iter m_begin{};
  Sent m_end{};
};

template <typename Iter, typename Sent>
subrange (Iter, Sent) -> subrange<Iter, Sent>;

template <typename Iter, typename Sent>
inline constexpr bool enable_borrowed_range<subrange<Iter, Sent>> = true;

} // namespace ktl::ranges

#endif // KTL_RANGES_CORE_H
