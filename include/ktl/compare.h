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
// Curated freestanding <compare> re-exports for the Lume kernel.

#ifndef KTL_COMPARE_H
#define KTL_COMPARE_H

#include <compare>

namespace ktl
{

using std::common_comparison_category;
using std::common_comparison_category_t;
using std::compare_partial_order_fallback;
using std::compare_strong_order_fallback;
using std::compare_three_way;
using std::compare_three_way_result;
using std::compare_three_way_result_t;
using std::compare_weak_order_fallback;
using std::is_eq;
using std::is_gt;
using std::is_gteq;
using std::is_lt;
using std::is_lteq;
using std::is_neq;
using std::partial_order;
using std::partial_ordering;
using std::strong_order;
using std::strong_ordering;
using std::three_way_comparable;
using std::three_way_comparable_with;
using std::weak_order;
using std::weak_ordering;

} // namespace ktl

#endif // KTL_COMPARE_H
