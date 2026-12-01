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
// Curated freestanding <functional> re-exports for the Lume kernel.

#ifndef KTL_FUNCTIONAL_H
#define KTL_FUNCTIONAL_H

#include <functional>

namespace ktl
{

using std::bind_back;
using std::bind_front;
using std::cref;
using std::equal_to;
using std::greater;
using std::greater_equal;
using std::identity;
using std::invoke;
using std::invoke_r;
using std::less;
using std::less_equal;
using std::not_equal_to;
using std::not_fn;
using std::ref;
using std::reference_wrapper;
#if __cplusplus > 202302L
using std::function_ref;
#endif

} // namespace ktl

#endif // KTL_FUNCTIONAL_H
