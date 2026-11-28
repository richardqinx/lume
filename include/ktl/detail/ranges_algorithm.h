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
// Freestanding C++23 range algorithm subset for the Lume kernel.

#ifndef KTL_DETAIL_RANGES_ALGORITHM_H
#define KTL_DETAIL_RANGES_ALGORITHM_H

#include <ktl/algorithm.h>
#include <ktl/detail/ranges_core.h>
#include <ktl/functional.h>
#include <ktl/iterator.h>
#include <ktl/utility.h>

namespace ktl::ranges
{

template <typename T>
struct minmax_result
{
  T min;
  T max;
};

template <typename Range, typename Predicate>
[[nodiscard]] constexpr auto adjacent_find (Range &&range, Predicate predicate)
{
  return ktl::adjacent_find (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range>
[[nodiscard]] constexpr auto adjacent_find (Range &&range)
{
  return ktl::adjacent_find (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Predicate>
[[nodiscard]] constexpr bool all_of (Range &&range, Predicate predicate)
{
  return ktl::all_of (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range, typename Predicate>
[[nodiscard]] constexpr bool any_of (Range &&range, Predicate predicate)
{
  return ktl::any_of (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range, typename Predicate>
[[nodiscard]] constexpr bool none_of (Range &&range, Predicate predicate)
{
  return ktl::none_of (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range, typename T>
[[nodiscard]] constexpr auto count (Range &&range, const T &value)
{
  return ktl::count (ktl::begin (range), ktl::end (range), value);
}

template <typename Range, typename Predicate>
[[nodiscard]] constexpr auto count_if (Range &&range, Predicate predicate)
{
  return ktl::count_if (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range, typename T>
[[nodiscard]] constexpr auto find (Range &&range, const T &value)
{
  return ktl::find (ktl::begin (range), ktl::end (range), value);
}

template <typename Range, typename Predicate>
[[nodiscard]] constexpr auto find_if (Range &&range, Predicate predicate)
{
  return ktl::find_if (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range, typename Predicate>
[[nodiscard]] constexpr auto find_if_not (Range &&range, Predicate predicate)
{
  return ktl::find_if_not (ktl::begin (range), ktl::end (range), predicate);
}

template <typename Range1, typename Range2>
[[nodiscard]] constexpr auto find_first_of (Range1 &&range1, Range2 &&range2)
{
  return ktl::find_first_of (ktl::begin (range1), ktl::end (range1),
                             ktl::begin (range2), ktl::end (range2));
}

template <typename Range1, typename Range2, typename Predicate>
[[nodiscard]] constexpr auto find_first_of (Range1 &&range1, Range2 &&range2,
                                             Predicate predicate)
{
  return ktl::find_first_of (ktl::begin (range1), ktl::end (range1),
                             ktl::begin (range2), ktl::end (range2), predicate);
}

template <typename Range1, typename Range2>
[[nodiscard]] constexpr auto search (Range1 &&range1, Range2 &&range2)
{
  return ktl::search (ktl::begin (range1), ktl::end (range1),
                      ktl::begin (range2), ktl::end (range2));
}

template <typename Range1, typename Range2, typename Predicate>
[[nodiscard]] constexpr auto search (Range1 &&range1, Range2 &&range2,
                                     Predicate predicate)
{
  return ktl::search (ktl::begin (range1), ktl::end (range1),
                      ktl::begin (range2), ktl::end (range2), predicate);
}

template <typename Range1, typename Range2>
[[nodiscard]] constexpr auto find_end (Range1 &&range1, Range2 &&range2)
{
  return ktl::find_end (ktl::begin (range1), ktl::end (range1),
                        ktl::begin (range2), ktl::end (range2));
}

template <typename Range1, typename Range2, typename Predicate>
[[nodiscard]] constexpr auto find_end (Range1 &&range1, Range2 &&range2,
                                       Predicate predicate)
{
  return ktl::find_end (ktl::begin (range1), ktl::end (range1),
                        ktl::begin (range2), ktl::end (range2), predicate);
}

template <typename Range, typename Size, typename T>
[[nodiscard]] constexpr auto search_n (Range &&range, Size count, const T &value)
{
  return ktl::search_n (ktl::begin (range), ktl::end (range), count, value);
}

template <typename Range, typename Size, typename T, typename Predicate>
[[nodiscard]] constexpr auto search_n (Range &&range, Size count, const T &value,
                                       Predicate predicate)
{
  return ktl::search_n (ktl::begin (range), ktl::end (range), count, value,
                        predicate);
}

template <typename Range, typename Function>
constexpr Function for_each (Range &&range, Function function)
{
  return ktl::for_each (ktl::begin (range), ktl::end (range), function);
}

template <typename Iterator, typename Size, typename Function>
constexpr Iterator for_each_n (Iterator first, Size count, Function function)
{
  return ktl::for_each_n (first, count, function);
}

template <typename Range, typename OutputIterator>
constexpr OutputIterator copy (Range &&range, OutputIterator result)
{
  return ktl::copy (ktl::begin (range), ktl::end (range), result);
}

template <typename Range, typename OutputIterator, typename Predicate>
constexpr OutputIterator copy_if (Range &&range, OutputIterator result,
                                  Predicate predicate)
{
  return ktl::copy_if (ktl::begin (range), ktl::end (range), result, predicate);
}

template <typename Range, typename T>
constexpr void fill (Range &&range, const T &value)
{
  ktl::fill (ktl::begin (range), ktl::end (range), value);
}

template <typename Iterator, typename Size, typename T>
constexpr Iterator fill_n (Iterator first, Size count, const T &value)
{
  return ktl::fill_n (first, count, value);
}

template <typename Range>
constexpr void reverse (Range &&range)
{
  ktl::reverse (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename OutputIterator, typename Function>
constexpr OutputIterator transform (Range &&range, OutputIterator result,
                                    Function function)
{
  return ktl::transform (ktl::begin (range), ktl::end (range), result, function);
}

template <typename Range1, typename Range2, typename OutputIterator,
          typename Function>
constexpr OutputIterator transform (Range1 &&range1, Range2 &&range2,
                                    OutputIterator result, Function function)
{
  return ktl::transform (ktl::begin (range1), ktl::end (range1),
                         ktl::begin (range2), result, function);
}

template <typename Range>
constexpr void sort (Range &&range)
{
  ktl::sort (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Compare>
constexpr void sort (Range &&range, Compare compare)
{
  ktl::sort (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range>
constexpr void stable_sort (Range &&range)
{
  ktl::stable_sort (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Compare>
constexpr void stable_sort (Range &&range, Compare compare)
{
  ktl::stable_sort (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range>
[[nodiscard]] constexpr bool is_sorted (Range &&range)
{
  return ktl::is_sorted (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Compare>
[[nodiscard]] constexpr bool is_sorted (Range &&range, Compare compare)
{
  return ktl::is_sorted (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range>
[[nodiscard]] constexpr auto is_sorted_until (Range &&range)
{
  return ktl::is_sorted_until (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Compare>
[[nodiscard]] constexpr auto is_sorted_until (Range &&range, Compare compare)
{
  return ktl::is_sorted_until (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range, typename T>
[[nodiscard]] constexpr bool binary_search (Range &&range, const T &value)
{
  return ktl::binary_search (ktl::begin (range), ktl::end (range), value);
}

template <typename Range, typename T, typename Compare>
[[nodiscard]] constexpr bool binary_search (Range &&range, const T &value,
                                            Compare compare)
{
  return ktl::binary_search (ktl::begin (range), ktl::end (range), value,
                             compare);
}

template <typename Range, typename T>
[[nodiscard]] constexpr auto lower_bound (Range &&range, const T &value)
{
  return ktl::lower_bound (ktl::begin (range), ktl::end (range), value);
}

template <typename Range, typename T, typename Compare>
[[nodiscard]] constexpr auto lower_bound (Range &&range, const T &value,
                                          Compare compare)
{
  return ktl::lower_bound (ktl::begin (range), ktl::end (range), value, compare);
}

template <typename Range, typename T>
[[nodiscard]] constexpr auto upper_bound (Range &&range, const T &value)
{
  return ktl::upper_bound (ktl::begin (range), ktl::end (range), value);
}

template <typename Range, typename T, typename Compare>
[[nodiscard]] constexpr auto upper_bound (Range &&range, const T &value,
                                          Compare compare)
{
  return ktl::upper_bound (ktl::begin (range), ktl::end (range), value, compare);
}

template <typename Range, typename T>
[[nodiscard]] constexpr auto equal_range (Range &&range, const T &value)
{
  return ktl::equal_range (ktl::begin (range), ktl::end (range), value);
}

template <typename Range, typename T, typename Compare>
[[nodiscard]] constexpr auto equal_range (Range &&range, const T &value,
                                          Compare compare)
{
  return ktl::equal_range (ktl::begin (range), ktl::end (range), value, compare);
}

template <typename Range, typename Compare>
[[nodiscard]] constexpr auto min_element (Range &&range, Compare compare)
{
  return ktl::min_element (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range>
[[nodiscard]] constexpr auto min_element (Range &&range)
{
  return ktl::min_element (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Compare>
[[nodiscard]] constexpr auto max_element (Range &&range, Compare compare)
{
  return ktl::max_element (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range>
[[nodiscard]] constexpr auto max_element (Range &&range)
{
  return ktl::max_element (ktl::begin (range), ktl::end (range));
}

template <typename Range, typename Compare>
[[nodiscard]] constexpr auto minmax_element (Range &&range, Compare compare)
{
  return ktl::minmax_element (ktl::begin (range), ktl::end (range), compare);
}

template <typename Range>
[[nodiscard]] constexpr auto minmax_element (Range &&range)
{
  return ktl::minmax_element (ktl::begin (range), ktl::end (range));
}

template <typename T>
[[nodiscard]] constexpr const T &min (const T &lhs, const T &rhs)
{
  return ktl::min (lhs, rhs);
}

template <typename T, typename Compare>
[[nodiscard]] constexpr const T &min (const T &lhs, const T &rhs,
                                      Compare compare)
{
  return compare (rhs, lhs) ? rhs : lhs;
}

template <typename T>
[[nodiscard]] constexpr const T &max (const T &lhs, const T &rhs)
{
  return ktl::max (lhs, rhs);
}

template <typename T, typename Compare>
[[nodiscard]] constexpr const T &max (const T &lhs, const T &rhs,
                                      Compare compare)
{
  return compare (lhs, rhs) ? rhs : lhs;
}

template <typename T>
[[nodiscard]] constexpr minmax_result<const T &>
minmax (const T &lhs, const T &rhs)
{
  auto result = ktl::minmax (lhs, rhs);
  return {result.first, result.second};
}

template <typename T, typename Compare>
[[nodiscard]] constexpr minmax_result<const T &>
minmax (const T &lhs, const T &rhs, Compare compare)
{
  return compare (rhs, lhs) ? minmax_result<const T &>{rhs, lhs}
                            : minmax_result<const T &>{lhs, rhs};
}

template <typename Range>
[[nodiscard]] constexpr auto minmax (Range &&range)
{
  auto result = ktl::ranges::minmax_element (ktl::forward<Range> (range));
  return minmax_result<const remove_cvref_t<decltype (*result.first)> &>{
      *result.first, *result.second};
}

template <typename Range, typename Generator>
constexpr void shuffle (Range &&range, Generator &&generator)
{
  ktl::shuffle (ktl::begin (range), ktl::end (range),
                ktl::forward<Generator> (generator));
}

} // namespace ktl::ranges

#endif // KTL_RANGES_ALGORITHM_H
