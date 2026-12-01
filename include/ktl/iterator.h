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
// Curated freestanding <iterator> re-exports for the Lume kernel.

#ifndef KTL_ITERATOR_H
#define KTL_ITERATOR_H

#include <iterator>

namespace ktl
{

using std::advance;
using std::begin;
using std::bidirectional_iterator;
using std::bidirectional_iterator_tag;
using std::cbegin;
using std::cend;
using std::contiguous_iterator;
using std::contiguous_iterator_tag;
using std::crbegin;
using std::crend;
using std::data;
using std::default_sentinel;
using std::default_sentinel_t;
using std::distance;
using std::empty;
using std::end;
using std::forward_iterator;
using std::forward_iterator_tag;
using std::input_iterator;
using std::input_iterator_tag;
using std::input_or_output_iterator;
using std::iter_difference_t;
using std::iter_reference_t;
using std::iter_rvalue_reference_t;
using std::iter_value_t;
using std::iterator_traits;
using std::make_reverse_iterator;
using std::next;
using std::output_iterator;
using std::output_iterator_tag;
using std::prev;
using std::random_access_iterator;
using std::random_access_iterator_tag;
using std::rbegin;
using std::rend;
using std::reverse_iterator;
using std::sentinel_for;
using std::size;
using std::sized_sentinel_for;
using std::ssize;
using std::unreachable_sentinel;
using std::unreachable_sentinel_t;

} // namespace ktl

#endif // KTL_ITERATOR_H
