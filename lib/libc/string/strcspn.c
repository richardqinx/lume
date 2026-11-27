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

#include <libc/string.h>

size_t strcspn(const char *s, const char *reject)
{
	const char *p;
	size_t count = 0;

	for (p = s; *p != '\0'; ++p) {
		const char *r;
		for (r = reject; *r != '\0' && *r != *p; ++r)
			;
		if (*r != '\0')
			break;
		++count;
	}
	return count;
}
