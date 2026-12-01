// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht

#include <stddef.h>
#include <stdint.h>
#include <libc/string.h>

typedef uintptr_t word;

#define lsize sizeof(word)
#define lmask (lsize - 1)

__attribute__((no_sanitize_address)) void *__unsanitized_memcpy(void *dest,
								const void *src,
								size_t count)
{
	char *d = (char *)dest;
	const char *s = (const char *)src;
	size_t len;

	if (count == 0 || dest == src)
		return dest;

	if (((uintptr_t)d | (uintptr_t)s) & lmask) {
		/* src and/or dest do not align on word boundary */
		if ((((uintptr_t)d ^ (uintptr_t)s) & lmask) || (count < lsize))
			len = count;
		else
			len = lsize - ((uintptr_t)d & lmask);

		count -= len;
		for (; len > 0; len--)
			*d++ = *s++;
	}
	for (len = count / lsize; len > 0; len--) {
		*(word *)d = *(word *)s;
		d += lsize;
		s += lsize;
	}
	for (len = count & lmask; len > 0; len--)
		*d++ = *s++;

	return dest;
}

/* Weak alias so arch assembly or KASAN can override memcpy. */
__typeof(__unsanitized_memcpy) memcpy
	__attribute__((weak, alias("__unsanitized_memcpy")));
