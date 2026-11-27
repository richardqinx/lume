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

#include <libc/stdlib.h>
#include <lume/assert.h>
#include <lume/unique_backtrace.h>

void __stack_chk_fail(void) __attribute__((__noreturn__));

void abort(void)
{
	LX_PANIC("abort() called");
}

void __stack_chk_fail(void)
{
	LX_CRASH_WITH_UNIQUE_BACKTRACE();
}
