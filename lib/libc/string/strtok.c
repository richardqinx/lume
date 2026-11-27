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

static char *token_state;

char *strtok(char *s, const char *delim)
{
	char *begin = s != (char *)0 ? s : token_state;
	if (begin == (char *)0)
		return (char *)0;

	begin += strspn(begin, delim);
	if (*begin == '\0') {
		token_state = (char *)0;
		return (char *)0;
	}

	char *end = strpbrk(begin, delim);
	if (end != (char *)0) {
		*end = '\0';
		token_state = end + 1;
	} else {
		token_state = (char *)0;
	}
	return begin;
}
