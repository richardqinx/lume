// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright 2002, Manuel J. Petit
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

size_t strlcat(char *dst, const char *src, size_t size)
{
	size_t j = strnlen(dst, size);
	size_t i;

	if (j == size)
		return size + strlen(src);

	dst += j;

	for (i = 0; i < size - j - 1 && src[i]; i++)
		dst[i] = src[i];

	dst[i] = '\0';

	return j + i + strlen(src + i);
}
