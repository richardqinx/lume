// SPDX-License-Identifier: MIT
// Copyright 2020 The Fuchsia Authors

#ifndef LIBC_ASSERT_H
#define LIBC_ASSERT_H

#include <lume/assert.h>

#ifdef NDEBUG
#define assert(expr) ((void)0)
#else
#define assert(expr) LX_ASSERT(expr)
#endif

#endif  // LIBC_ASSERT_H
