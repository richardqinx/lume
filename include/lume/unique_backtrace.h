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

#ifndef LUME_UNIQUE_BACKTRACE_H
#define LUME_UNIQUE_BACKTRACE_H

/* Keep each crash site distinct from identical code folded by the toolchain. */
#define LX_ENSURE_UNIQUE_BACKTRACE()                                      \
  ({                                                                      \
    static const char lx_unique_backtrace_instance = 0;                   \
    __asm__ volatile ("" : : "r" (&lx_unique_backtrace_instance));       \
  })

#define LX_CRASH_WITH_UNIQUE_BACKTRACE()                                  \
  (LX_ENSURE_UNIQUE_BACKTRACE (), __builtin_trap ())

#endif /* LUME_UNIQUE_BACKTRACE_H */
