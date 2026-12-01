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
// Curated freestanding <ratio> re-exports for the Lume kernel.

#ifndef KTL_RATIO_H
#define KTL_RATIO_H

#include <ratio>

namespace ktl
{

using std::centi;
using std::deci;
using std::giga;
using std::kilo;
using std::mega;
using std::micro;
using std::milli;
using std::nano;
using std::ratio;
using std::ratio_add;
using std::ratio_divide;
using std::ratio_equal;
using std::ratio_equal_v;
using std::ratio_greater;
using std::ratio_greater_equal;
using std::ratio_greater_equal_v;
using std::ratio_greater_v;
using std::ratio_less;
using std::ratio_less_equal;
using std::ratio_less_equal_v;
using std::ratio_less_v;
using std::ratio_multiply;
using std::ratio_not_equal;
using std::ratio_not_equal_v;
using std::ratio_subtract;
using std::tera;

} // namespace ktl

#endif // KTL_RATIO_H
