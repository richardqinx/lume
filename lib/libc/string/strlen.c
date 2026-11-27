// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright (c) 2008 Travis Geiselbrecht

#include <libc/string.h>

size_t strlen(const char *s)
{
	size_t i = 0;

	while (s[i])
		i += 1;

	return i;
}
