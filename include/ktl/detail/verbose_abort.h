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
// Verbose abort hook for freestanding ktl runtime checks.

#ifndef KTL_DETAIL_VERBOSE_ABORT_H
#define KTL_DETAIL_VERBOSE_ABORT_H

namespace ktl::detail
{

[[noreturn]] void
__ktl_verbose_abort (const char *format, ...) noexcept
    __attribute__ ((__noinline__, __format__ (__printf__, 1, 2)));

} // namespace ktl::detail

#endif // KTL_DETAIL_VERBOSE_ABORT_H
