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

static unsigned char ascii_tolower(unsigned char c)
{
	if (c >= (unsigned char)'A' && c <= (unsigned char)'Z')
		return (unsigned char)(c + ((unsigned char)'a' - (unsigned char)'A'));
	return c;
}

int strnicmp(const char *s1, const char *s2, size_t count)
{
	while (count != 0) {
		const unsigned char c1 = ascii_tolower((unsigned char)*s1++);
		const unsigned char c2 = ascii_tolower((unsigned char)*s2++);
		if (c1 != c2 || c1 == '\0')
			return (int)c1 - (int)c2;
		--count;
	}
	return 0;
}

int strncasecmp(const char *s1, const char *s2, size_t count)
{
	return strnicmp(s1, s2, count);
}
