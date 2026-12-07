/*
 * Lume Kernel
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Richard Qin
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 * Adapted from Fuchsia Zircon's kernel/include/trace.h (MIT license).
 */
// Per-file compile-time local tracing macros backed by klog.
//
// Callers define `#define LOCAL_TRACE 0` (or a verbosity level > 0) in a
// translation unit before using LTRACE* macros.  When LOCAL_TRACE is 0, the
// compiler eliminates all tracing code with zero runtime overhead.

#ifndef LUME_TRACE_H
#define LUME_TRACE_H

#include <lume/klog.h>

#define LTRACE_ENTRY                                                          \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE)                                                        \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s: entry\n", __func__);            \
        }                                                                     \
    }                                                                         \
  while (0)

#define LTRACE_EXIT                                                           \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE)                                                        \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s: exit\n", __func__);             \
        }                                                                     \
    }                                                                         \
  while (0)

#define LTRACE_ENTRY_OBJ                                                      \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE)                                                        \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s: entry obj %p\n", __func__,      \
                       static_cast<const void *> (this));                     \
        }                                                                     \
    }                                                                         \
  while (0)

#define LTRACE_EXIT_OBJ                                                       \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE)                                                        \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s: exit obj %p\n", __func__,       \
                       static_cast<const void *> (this));                     \
        }                                                                     \
    }                                                                         \
  while (0)

#define LTRACE                                                                \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE)                                                        \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s:%d\n", __func__, __LINE__);      \
        }                                                                     \
    }                                                                         \
  while (0)

#define LTRACEF(fmt, ...)                                                     \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE)                                                        \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s:%d: " fmt, __func__,             \
                       __LINE__, ##__VA_ARGS__);                              \
        }                                                                     \
    }                                                                         \
  while (0)

#define LTRACEF_LEVEL(level, fmt, ...)                                        \
  do                                                                          \
    {                                                                         \
      if (LOCAL_TRACE >= (level))                                             \
        {                                                                     \
          klog_printf (log_level::DEBUG, "%s:%d: " fmt, __func__,             \
                       __LINE__, ##__VA_ARGS__);                              \
        }                                                                     \
    }                                                                         \
  while (0)

#endif // LUME_TRACE_H
