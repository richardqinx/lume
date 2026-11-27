// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright 2001, Manuel J. Petit
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

char *strrchr(const char *s, int c)
{
	const char *last = NULL;
	char target = (char)c;

	while (*s) {
		if (*s == target)
			last = s;
		s += 1;
	}

	if (target == '\0')
		return (char *)s;

	return (char *)last;
}
