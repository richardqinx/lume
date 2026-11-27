// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

char *strchr(const char *s, int c)
{
	for (; *s != (char)c; ++s) {
		if (*s == '\0')
			return NULL;
	}
	return (char *)s;
}
