// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright 2002, Manuel J. Petit
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

size_t strlcpy(char *dst, const char *src, size_t size)
{
	size_t i = 0;

	if (!size)
		return strlen(src);

	for (i = 0; i < size - 1 && src[i]; i++)
		dst[i] = src[i];

	dst[i] = '\0';

	return i + strlen(src + i);
}
