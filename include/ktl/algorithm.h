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
// Curated freestanding <algorithm> re-exports for the Lume kernel.

#ifndef KTL_ALGORITHM_H
#define KTL_ALGORITHM_H

#include <algorithm>

namespace ktl
{

using std::adjacent_find;
using std::all_of;
using std::any_of;
using std::binary_search;
using std::clamp;
using std::copy;
using std::copy_if;
using std::count;
using std::count_if;
using std::equal;
using std::equal_range;
using std::fill;
using std::fill_n;
using std::find;
using std::find_end;
using std::find_first_of;
using std::find_if;
using std::find_if_not;
using std::for_each;
using std::for_each_n;
using std::is_sorted;
using std::is_sorted_until;
using std::lower_bound;
using std::max;
using std::max_element;
using std::min;
using std::min_element;
using std::minmax;
using std::minmax_element;
using std::none_of;
using std::reverse;
using std::search;
using std::search_n;
using std::shuffle;
using std::sort;
using std::stable_sort;
using std::transform;
using std::upper_bound;

namespace ranges
{

using std::ranges::adjacent_find;
using std::ranges::all_of;
using std::ranges::any_of;
using std::ranges::binary_search;
using std::ranges::clamp;
using std::ranges::contains;
using std::ranges::contains_subrange;
using std::ranges::copy;
using std::ranges::copy_if;
using std::ranges::count;
using std::ranges::count_if;
using std::ranges::equal;
using std::ranges::equal_range;
using std::ranges::fill;
using std::ranges::fill_n;
using std::ranges::find;
using std::ranges::find_end;
using std::ranges::find_first_of;
using std::ranges::find_if;
using std::ranges::find_if_not;
using std::ranges::fold_left;
using std::ranges::for_each;
using std::ranges::for_each_n;
using std::ranges::is_sorted;
using std::ranges::is_sorted_until;
using std::ranges::lower_bound;
using std::ranges::max;
using std::ranges::max_element;
using std::ranges::min;
using std::ranges::min_element;
using std::ranges::minmax;
using std::ranges::minmax_element;
using std::ranges::none_of;
using std::ranges::reverse;
using std::ranges::search;
using std::ranges::search_n;
using std::ranges::shuffle;
using std::ranges::sort;
using std::ranges::stable_sort;
using std::ranges::transform;
using std::ranges::upper_bound;

} // namespace ranges

} // namespace ktl

#endif // KTL_ALGORITHM_H
