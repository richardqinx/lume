// SPDX-License-Identifier: MIT
// Copyright 2020 The Fuchsia Authors

#include <ktl/utility.h>
#include <libc/stdarg.h>
#include <libc/stdio.h>
#include <libc/string-file.h>

int
vsnprintf (char *buf, size_t len, const char *fmt, va_list args)
{
  string_file out ({ buf, len });
  int ret = vfprintf (&out, fmt, args);
  ktl::move (out).take ();
  return ret;
}

int
snprintf (char *buf, size_t len, const char *fmt, ...)
{
  va_list args;
  va_start (args, fmt);
  int result = vsnprintf (buf, len, fmt, args);
  va_end (args);
  return result;
}
