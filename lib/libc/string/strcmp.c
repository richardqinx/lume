// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

int strcmp(const char *cs, const char *ct)
{
	const unsigned char *u1 = (const unsigned char *)cs;
	const unsigned char *u2 = (const unsigned char *)ct;
	int res;

	while (1) {
		res = (int)*u1 - (int)*u2++;
		if (res != 0 || !*u1++)
			break;
	}

	return res;
}
