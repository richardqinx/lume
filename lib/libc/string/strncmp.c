// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

int strncmp(const char *cs, const char *ct, size_t count)
{
	const unsigned char *u1 = (const unsigned char *)cs;
	const unsigned char *u2 = (const unsigned char *)ct;
	int res = 0;

	while (count > 0) {
		res = (int)*u1 - (int)*u2++;
		if (res != 0 || !*u1++)
			break;
		count--;
	}

	return res;
}
