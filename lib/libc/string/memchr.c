// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright 2001, Manuel J. Petit
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

void *memchr(const void *buf, int c, size_t len)
{
	const unsigned char *b = buf;
	unsigned char x = (unsigned char)c;

	for (size_t i = 0; i < len; i++) {
		if (b[i] == x)
			return (void *)(b + i);
	}

	return NULL;
}
