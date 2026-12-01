// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright 2001, Travis Geiselbrecht
// Copyright 2005, Michael Noisternig
// Copyright (c) 2008 Travis Geiselbrecht

#include <stddef.h>
#include <stdint.h>
#include <libc/string.h>

__attribute__((no_sanitize_address)) void *__unsanitized_memset(void *s, int c,
								size_t count)
{
	char *xs = (char *)s;
	size_t len = (-(size_t)s) & (sizeof(size_t) - 1);
	size_t cc = c & 0xff;

	if (count > len) {
		count -= len;
		cc |= cc << 8;
		cc |= cc << 16;
		if (sizeof(size_t) == 8)
			cc |= (size_t)((uint64_t)cc << 32);

		/* Write to non-aligned memory byte-wise. */
		for (; len > 0; len--)
			*xs++ = (char)c;

		/* Write to aligned memory word-wise. */
		for (len = count / sizeof(size_t); len > 0; len--) {
			*((size_t *)xs) = cc;
			xs += sizeof(size_t);
		}

		count &= sizeof(size_t) - 1;
	}

	/* Write remaining bytes. */
	for (; count > 0; count--)
		*xs++ = (char)c;

	return s;
}

/* Weak alias so arch assembly or KASAN can override memset. */
__typeof(__unsanitized_memset) memset
	__attribute__((weak, alias("__unsanitized_memset")));
