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
// Freestanding C++23 <algorithm> minimal subset for the Lume kernel.

#ifndef KTL_ALGORITHM_H
#define KTL_ALGORITHM_H

#include <ktl/iterator.h>
#include <ktl/functional.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

namespace detail
{

template <typename RandomIt, typename Compare>
constexpr void insertion_sort (RandomIt first, RandomIt last, Compare compare)
{
  for (RandomIt current = first + 1; current != last; ++current)
    {
      auto value = ktl::move (*current);
      RandomIt hole = current;
      while (hole != first && compare (value, *(hole - 1)))
        {
          *hole = ktl::move (*(hole - 1));
          --hole;
        }
      *hole = ktl::move (value);
    }
}

template <typename RandomIt, typename Compare>
constexpr void sift_down (RandomIt first, ptrdiff_t count, ptrdiff_t root,
                          Compare compare)
{
  for (;;)
    {
      const ptrdiff_t child = root * 2 + 1;
      if (child >= count)
        return;

      ptrdiff_t selected = root;
      if (compare (*(first + selected), *(first + child)))
        selected = child;
      if (child + 1 < count
          && compare (*(first + selected), *(first + child + 1)))
        selected = child + 1;
      if (selected == root)
        return;

      ktl::swap (*(first + root), *(first + selected));
      root = selected;
    }
}

template <typename RandomIt, typename Compare>
constexpr void heap_sort (RandomIt first, RandomIt last, Compare compare)
{
  const ptrdiff_t count = last - first;
  for (ptrdiff_t root = count / 2; root > 0; --root)
    sift_down (first, count, root - 1, compare);

  for (ptrdiff_t end = count; end > 1; --end)
    {
      ktl::swap (*first, *(first + end - 1));
      sift_down (first, end - 1, 0, compare);
    }
}

template <typename BidirectionalIt>
constexpr void reverse_range (BidirectionalIt first, BidirectionalIt last)
{
  while (first != last)
    {
      --last;
      if (first == last)
        return;
      ktl::swap (*first, *last);
      ++first;
    }
}

template <typename RandomIt>
constexpr RandomIt rotate_range (RandomIt first, RandomIt middle,
                                 RandomIt last)
{
  if (first == middle)
    return last;
  if (middle == last)
    return first;

  reverse_range (first, middle);
  reverse_range (middle, last);
  reverse_range (first, last);
  return first + (last - middle);
}

template <typename RandomIt, typename Compare>
constexpr RandomIt lower_bound_range (RandomIt first, RandomIt last,
                                      const remove_cvref_t<decltype (*first)> &value,
                                      Compare compare)
{
  ptrdiff_t count = last - first;
  while (count > 0)
    {
      const ptrdiff_t step = count / 2;
      RandomIt middle = first + step;
      if (compare (*middle, value))
        {
          first = ++middle;
          count -= step + 1;
        }
      else
        count = step;
    }
  return first;
}

template <typename RandomIt, typename Compare>
constexpr RandomIt upper_bound_range (RandomIt first, RandomIt last,
                                      const remove_cvref_t<decltype (*first)> &value,
                                      Compare compare)
{
  ptrdiff_t count = last - first;
  while (count > 0)
    {
      const ptrdiff_t step = count / 2;
      RandomIt middle = first + step;
      if (!compare (value, *middle))
        {
          first = ++middle;
          count -= step + 1;
        }
      else
        count = step;
    }
  return first;
}

template <typename RandomIt, typename Compare>
constexpr void inplace_merge (RandomIt first, RandomIt middle, RandomIt last,
                              Compare compare)
{
  const ptrdiff_t first_count = middle - first;
  const ptrdiff_t second_count = last - middle;
  if (first_count == 0 || second_count == 0)
    return;
  if (first_count + second_count == 2)
    {
      if (compare (*middle, *first))
        ktl::swap (*first, *middle);
      return;
    }

  RandomIt first_cut;
  RandomIt second_cut;
  if (first_count > second_count)
    {
      first_cut = first + first_count / 2;
      second_cut = lower_bound_range (middle, last, *first_cut, compare);
    }
  else
    {
      second_cut = middle + second_count / 2;
      first_cut = upper_bound_range (first, middle, *second_cut, compare);
    }

  const RandomIt new_middle = rotate_range (first_cut, middle, second_cut);
  inplace_merge (first, first_cut, new_middle, compare);
  inplace_merge (new_middle, second_cut, last, compare);
}

template <typename RandomIt, typename Compare>
constexpr void stable_sort_impl (RandomIt first, RandomIt last, Compare compare)
{
  const ptrdiff_t count = last - first;
  if (count < 2)
    return;
  if (count < 16)
    {
      insertion_sort (first, last, compare);
      return;
    }

  RandomIt middle = first + count / 2;
  stable_sort_impl (first, middle, compare);
  stable_sort_impl (middle, last, compare);
  inplace_merge (first, middle, last, compare);
}

} // namespace detail

template <typename T>
[[nodiscard]] constexpr const T &
min (const T &a, const T &b)
{
  return (b < a) ? b : a;
}

template <typename T>
[[nodiscard]] constexpr const T &
max (const T &a, const T &b)
{
  return (a < b) ? b : a;
}

template <typename T>
[[nodiscard]] constexpr const T &
clamp (const T &v, const T &lo, const T &hi)
{
  if (v < lo)
    {
      return lo;
    }
  if (hi < v)
    {
      return hi;
    }
  return v;
}

template <typename ForwardIt, typename T>
constexpr void
fill (ForwardIt first, ForwardIt last, const T &value)
{
  for (; first != last; ++first)
    {
      *first = value;
    }
}

template <typename OutputIt, typename T>
constexpr OutputIt
fill_n (OutputIt first, size_t count, const T &value)
{
  for (size_t i = 0; i < count; ++i, ++first)
    {
      *first = value;
    }
  return first;
}

template <typename InputIt, typename OutputIt>
constexpr OutputIt
copy (InputIt first, InputIt last, OutputIt d_first)
{
  for (; first != last; ++first, ++d_first)
    {
      *d_first = *first;
    }
  return d_first;
}

template <typename InputIt, typename OutputIt>
constexpr OutputIt
copy_n (InputIt first, size_t count, OutputIt result)
{
  for (size_t i = 0; i < count; ++i, ++first, ++result)
    {
      *result = *first;
    }
  return result;
}

template <typename InputIt1, typename InputIt2>
[[nodiscard]] constexpr bool
equal (InputIt1 first1, InputIt1 last1, InputIt2 first2)
{
  for (; first1 != last1; ++first1, ++first2)
    {
      if (!(*first1 == *first2))
        {
          return false;
        }
    }
  return true;
}

template <typename InputIt, typename T>
[[nodiscard]] constexpr InputIt
find (InputIt first, InputIt last, const T &value)
{
  for (; first != last; ++first)
    {
      if (*first == value)
        {
          return first;
        }
    }
  return last;
}

template <typename InputIt, typename UnaryPred>
[[nodiscard]] constexpr InputIt
find_if (InputIt first, InputIt last, UnaryPred pred)
{
  for (; first != last; ++first)
    if (ktl::invoke (pred, *first))
      return first;
  return last;
}

template <typename InputIt, typename Function>
constexpr Function for_each (InputIt first, InputIt last, Function function)
{
  for (; first != last; ++first)
    ktl::invoke (function, *first);
  return function;
}

template <typename InputIt, typename Size, typename Function>
constexpr InputIt for_each_n (InputIt first, Size count, Function function)
{
  for (Size i = 0; i < count; ++i, ++first)
    ktl::invoke (function, *first);
  return first;
}

template <typename ForwardIt, typename BinaryPred>
[[nodiscard]] constexpr ForwardIt
adjacent_find (ForwardIt first, ForwardIt last, BinaryPred pred)
{
  if (first == last)
    return last;
  ForwardIt next = first;
  ++next;
  for (; next != last; ++first, ++next)
    if (pred (*first, *next))
      return first;
  return last;
}

template <typename ForwardIt>
[[nodiscard]] constexpr ForwardIt
adjacent_find (ForwardIt first, ForwardIt last)
{
  return ktl::adjacent_find (first, last,
                             [] (const auto &lhs, const auto &rhs) {
                               return lhs == rhs;
                             });
}

template <typename InputIt, typename UnaryPred>
[[nodiscard]] constexpr bool
all_of (InputIt first, InputIt last, UnaryPred pred)
{
  for (; first != last; ++first)
    if (!pred (*first))
      return false;
  return true;
}

template <typename InputIt, typename UnaryPred>
[[nodiscard]] constexpr bool
any_of (InputIt first, InputIt last, UnaryPred pred)
{
  for (; first != last; ++first)
    if (pred (*first))
      return true;
  return false;
}

template <typename InputIt, typename UnaryPred>
[[nodiscard]] constexpr bool
none_of (InputIt first, InputIt last, UnaryPred pred)
{
  return !ktl::any_of (first, last, pred);
}

template <typename InputIt, typename T, typename BinaryPred>
[[nodiscard]] constexpr ptrdiff_t
count (InputIt first, InputIt last, const T &value, BinaryPred pred)
{
  ptrdiff_t result = 0;
  for (; first != last; ++first)
    if (pred (*first, value))
      ++result;
  return result;
}

template <typename InputIt, typename T>
[[nodiscard]] constexpr ptrdiff_t
count (InputIt first, InputIt last, const T &value)
{
  return ktl::count (first, last, value,
                     [] (const auto &lhs, const auto &rhs) {
                       return lhs == rhs;
                     });
}

template <typename InputIt, typename UnaryPred>
[[nodiscard]] constexpr ptrdiff_t
count_if (InputIt first, InputIt last, UnaryPred pred)
{
  ptrdiff_t result = 0;
  for (; first != last; ++first)
    if (pred (*first))
      ++result;
  return result;
}

template <typename InputIt, typename UnaryPred>
[[nodiscard]] constexpr InputIt
find_if_not (InputIt first, InputIt last, UnaryPred pred)
{
  for (; first != last; ++first)
    if (!pred (*first))
      return first;
  return last;
}

template <typename InputIt1, typename InputIt2, typename BinaryPred>
[[nodiscard]] constexpr InputIt1
find_first_of (InputIt1 first1, InputIt1 last1, InputIt2 first2, InputIt2 last2,
               BinaryPred pred)
{
  for (; first1 != last1; ++first1)
    for (InputIt2 current = first2; current != last2; ++current)
      if (pred (*first1, *current))
        return first1;
  return last1;
}

template <typename InputIt1, typename InputIt2>
[[nodiscard]] constexpr InputIt1
find_first_of (InputIt1 first1, InputIt1 last1, InputIt2 first2,
               InputIt2 last2)
{
  return ktl::find_first_of (first1, last1, first2, last2,
                             [] (const auto &lhs, const auto &rhs) {
                               return lhs == rhs;
                             });
}

template <typename ForwardIt1, typename ForwardIt2, typename BinaryPred>
[[nodiscard]] constexpr ForwardIt1
search (ForwardIt1 first1, ForwardIt1 last1, ForwardIt2 first2,
        ForwardIt2 last2, BinaryPred pred)
{
  if (first2 == last2)
    return first1;

  for (; first1 != last1; ++first1)
    {
      ForwardIt1 current1 = first1;
      ForwardIt2 current2 = first2;
      while (current1 != last1 && current2 != last2
             && pred (*current1, *current2))
        {
          ++current1;
          ++current2;
        }
      if (current2 == last2)
        return first1;
      if (current1 == last1)
        return last1;
    }
  return last1;
}

template <typename ForwardIt1, typename ForwardIt2>
[[nodiscard]] constexpr ForwardIt1
search (ForwardIt1 first1, ForwardIt1 last1, ForwardIt2 first2,
        ForwardIt2 last2)
{
  return ktl::search (first1, last1, first2, last2,
                      [] (const auto &lhs, const auto &rhs) {
                        return lhs == rhs;
                      });
}

template <typename ForwardIt, typename Size, typename T, typename BinaryPred>
[[nodiscard]] constexpr ForwardIt
search_n (ForwardIt first, ForwardIt last, Size count, const T &value,
          BinaryPred pred)
{
  if (count <= 0)
    return first;

  for (; first != last; ++first)
    {
      ForwardIt current = first;
      Size matched = 0;
      while (current != last && matched < count && pred (*current, value))
        {
          ++current;
          ++matched;
        }
      if (matched == count)
        return first;
      if (current == last)
        return last;
    }
  return last;
}

template <typename ForwardIt, typename Size, typename T>
[[nodiscard]] constexpr ForwardIt
search_n (ForwardIt first, ForwardIt last, Size count, const T &value)
{
  return ktl::search_n (first, last, count, value,
                        [] (const auto &lhs, const auto &rhs) {
                          return lhs == rhs;
                        });
}

template <typename ForwardIt1, typename ForwardIt2, typename BinaryPred>
[[nodiscard]] constexpr ForwardIt1
find_end (ForwardIt1 first1, ForwardIt1 last1, ForwardIt2 first2,
          ForwardIt2 last2, BinaryPred pred)
{
  if (first2 == last2)
    return last1;

  ForwardIt1 result = last1;
  for (ForwardIt1 current = first1; current != last1; ++current)
    {
      ForwardIt1 match = ktl::search (current, last1, first2, last2, pred);
      if (match == last1)
        break;
      result = match;
      current = match;
    }
  return result;
}

template <typename ForwardIt1, typename ForwardIt2>
[[nodiscard]] constexpr ForwardIt1
find_end (ForwardIt1 first1, ForwardIt1 last1, ForwardIt2 first2,
          ForwardIt2 last2)
{
  return ktl::find_end (first1, last1, first2, last2,
                        [] (const auto &lhs, const auto &rhs) {
                          return lhs == rhs;
                        });
}

template <typename InputIt, typename OutputIt, typename UnaryPred>
constexpr OutputIt
copy_if (InputIt first, InputIt last, OutputIt result, UnaryPred pred)
{
  for (; first != last; ++first)
    if (pred (*first))
      {
        *result = *first;
        ++result;
      }
  return result;
}

template <typename InputIt, typename OutputIt, typename UnaryOperation>
constexpr OutputIt
transform (InputIt first, InputIt last, OutputIt result, UnaryOperation operation)
{
  for (; first != last; ++first, ++result)
    *result = operation (*first);
  return result;
}

template <typename InputIt1, typename InputIt2, typename OutputIt,
          typename BinaryOperation>
constexpr OutputIt
transform (InputIt1 first1, InputIt1 last1, InputIt2 first2, OutputIt result,
           BinaryOperation operation)
{
  for (; first1 != last1; ++first1, ++first2, ++result)
    *result = operation (*first1, *first2);
  return result;
}

template <typename BidirectionalIt>
constexpr void reverse (BidirectionalIt first, BidirectionalIt last)
{
  detail::reverse_range (first, last);
}

template <typename ForwardIt, typename Compare>
[[nodiscard]] constexpr ForwardIt
min_element (ForwardIt first, ForwardIt last, Compare compare)
{
  if (first == last)
    return last;
  ForwardIt result = first;
  for (++first; first != last; ++first)
    if (compare (*first, *result))
      result = first;
  return result;
}

template <typename ForwardIt>
[[nodiscard]] constexpr ForwardIt
min_element (ForwardIt first, ForwardIt last)
{
  return ktl::min_element (first, last,
                           [] (const auto &lhs, const auto &rhs) {
                             return lhs < rhs;
                           });
}

template <typename ForwardIt, typename Compare>
[[nodiscard]] constexpr ForwardIt
max_element (ForwardIt first, ForwardIt last, Compare compare)
{
  if (first == last)
    return last;
  ForwardIt result = first;
  for (++first; first != last; ++first)
    if (compare (*result, *first))
      result = first;
  return result;
}

template <typename ForwardIt>
[[nodiscard]] constexpr ForwardIt
max_element (ForwardIt first, ForwardIt last)
{
  return ktl::max_element (first, last,
                           [] (const auto &lhs, const auto &rhs) {
                             return lhs < rhs;
                           });
}

template <typename ForwardIt, typename Compare>
[[nodiscard]] constexpr auto
minmax_element (ForwardIt first, ForwardIt last, Compare compare)
{
  return ktl::pair (ktl::min_element (first, last, compare),
                    ktl::max_element (first, last, compare));
}

template <typename ForwardIt>
[[nodiscard]] constexpr auto minmax_element (ForwardIt first, ForwardIt last)
{
  return ktl::minmax_element (first, last,
                              [] (const auto &lhs, const auto &rhs) {
                                return lhs < rhs;
                              });
}

template <typename T, typename Compare>
[[nodiscard]] constexpr ktl::pair<const T &, const T &>
minmax (const T &a, const T &b, Compare compare)
{
  if (compare (b, a))
    return {b, a};
  return {a, b};
}

template <typename T>
[[nodiscard]] constexpr ktl::pair<const T &, const T &>
minmax (const T &a, const T &b)
{
  return ktl::minmax (a, b, [] (const auto &lhs, const auto &rhs) {
    return lhs < rhs;
  });
}

template <typename RandomIt, typename Compare>
constexpr void sort (RandomIt first, RandomIt last, Compare compare)
{
  detail::heap_sort (first, last, compare);
}

template <typename RandomIt>
constexpr void sort (RandomIt first, RandomIt last)
{
  ktl::sort (first, last, [] (const auto &lhs, const auto &rhs) {
    return lhs < rhs;
  });
}

template <typename RandomIt, typename Compare>
constexpr void stable_sort (RandomIt first, RandomIt last, Compare compare)
{
  detail::stable_sort_impl (first, last, compare);
}

template <typename RandomIt>
constexpr void stable_sort (RandomIt first, RandomIt last)
{
  ktl::stable_sort (first, last, [] (const auto &lhs, const auto &rhs) {
    return lhs < rhs;
  });
}

template <typename RandomIt, typename Compare>
[[nodiscard]] constexpr bool is_sorted (RandomIt first, RandomIt last,
                                        Compare compare)
{
  if (first == last)
    return true;
  RandomIt next = first;
  ++next;
  for (; next != last; ++first, ++next)
    if (compare (*next, *first))
      return false;
  return true;
}

template <typename RandomIt>
[[nodiscard]] constexpr bool is_sorted (RandomIt first, RandomIt last)
{
  return ktl::is_sorted (first, last, [] (const auto &lhs, const auto &rhs) {
    return lhs < rhs;
  });
}

template <typename RandomIt, typename Compare>
[[nodiscard]] constexpr RandomIt is_sorted_until (RandomIt first, RandomIt last,
                                                  Compare compare)
{
  if (first == last)
    return last;
  RandomIt next = first;
  ++next;
  for (; next != last; ++first, ++next)
    if (compare (*next, *first))
      return next;
  return last;
}

template <typename RandomIt>
[[nodiscard]] constexpr RandomIt is_sorted_until (RandomIt first, RandomIt last)
{
  return ktl::is_sorted_until (first, last,
                               [] (const auto &lhs, const auto &rhs) {
                                 return lhs < rhs;
                               });
}

template <typename RandomIt, typename Value, typename Compare>
[[nodiscard]] constexpr RandomIt lower_bound (RandomIt first, RandomIt last,
                                              const Value &value, Compare compare)
{
  return detail::lower_bound_range (first, last, value, compare);
}

template <typename RandomIt, typename Value>
[[nodiscard]] constexpr RandomIt lower_bound (RandomIt first, RandomIt last,
                                              const Value &value)
{
  return ktl::lower_bound (first, last, value,
                           [] (const auto &lhs, const auto &rhs) {
                             return lhs < rhs;
                           });
}

template <typename RandomIt, typename Value, typename Compare>
[[nodiscard]] constexpr RandomIt upper_bound (RandomIt first, RandomIt last,
                                              const Value &value, Compare compare)
{
  return detail::upper_bound_range (first, last, value, compare);
}

template <typename RandomIt, typename Value>
[[nodiscard]] constexpr RandomIt upper_bound (RandomIt first, RandomIt last,
                                              const Value &value)
{
  return ktl::upper_bound (first, last, value,
                           [] (const auto &lhs, const auto &rhs) {
                             return lhs < rhs;
                           });
}

template <typename RandomIt, typename Value, typename Compare>
[[nodiscard]] constexpr bool binary_search (RandomIt first, RandomIt last,
                                            const Value &value, Compare compare)
{
  first = ktl::lower_bound (first, last, value, compare);
  return first != last && !compare (value, *first);
}

template <typename RandomIt, typename Value>
[[nodiscard]] constexpr bool binary_search (RandomIt first, RandomIt last,
                                            const Value &value)
{
  return ktl::binary_search (first, last, value,
                             [] (const auto &lhs, const auto &rhs) {
                               return lhs < rhs;
                             });
}

template <typename RandomIt, typename Value, typename Compare>
[[nodiscard]] constexpr auto equal_range (RandomIt first, RandomIt last,
                                          const Value &value, Compare compare)
{
  return ktl::pair (ktl::lower_bound (first, last, value, compare),
                    ktl::upper_bound (first, last, value, compare));
}

template <typename RandomIt, typename Value>
[[nodiscard]] constexpr auto equal_range (RandomIt first, RandomIt last,
                                          const Value &value)
{
  return ktl::equal_range (first, last, value,
                           [] (const auto &lhs, const auto &rhs) {
                             return lhs < rhs;
                           });
}

template <typename RandomIt, typename Generator>
constexpr void shuffle (RandomIt first, RandomIt last, Generator &&generator)
{
  using result_type = remove_cvref_t<decltype (generator ())>;
  using unsigned_type = make_unsigned_t<result_type>;

  for (ptrdiff_t count = last - first; count > 1; --count)
    {
      const unsigned_type range
          = static_cast<unsigned_type> (generator.max ())
            - static_cast<unsigned_type> (generator.min ());
      const unsigned_type bucket
          = range / static_cast<unsigned_type> (count);
      const unsigned_type limit
          = bucket * static_cast<unsigned_type> (count);
      unsigned_type sample;
      do
        sample = static_cast<unsigned_type> (generator ())
                 - static_cast<unsigned_type> (generator.min ());
      while (sample >= limit);

      ktl::swap (*(first + count - 1),
                 *(first + static_cast<ptrdiff_t> (sample / bucket)));
    }
}

} // namespace ktl

#endif // KTL_ALGORITHM_H
