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
 */
// Kernel assertion and panic macros for Lume (adapted from Zircon's assert.h).

#ifndef LUME_ASSERT_H
#define LUME_ASSERT_H

#ifndef LX_DEBUG_ASSERT_IMPLEMENTED
#ifdef CONFIG_DEBUG_KERNEL
#define LX_DEBUG_ASSERT_IMPLEMENTED 1
#else
#define LX_DEBUG_ASSERT_IMPLEMENTED 0
#endif
#endif

#ifdef __cplusplus
extern "C"
{
#endif

  void lume_panic (const char *fmt, ...)
      __attribute__ ((__noreturn__, __noinline__, __format__ (__printf__, 1, 2)));
  void lume_assert_fail (const char *file, int line, const char *expr)
      __attribute__ ((__noreturn__, __noinline__));
  void lume_assert_fail_msg (const char *file, int line, const char *expr,
                             const char *fmt, ...)
      __attribute__ ((__noreturn__, __noinline__, __format__ (__printf__, 4, 5)));

#ifdef __cplusplus
}
#endif

#define LX_PANIC(fmt, ...) lume_panic ((fmt), ##__VA_ARGS__)

#ifdef __cplusplus

// Use `if (x) [[likely]] {}` rather than `if (!(x))` so accidental assignment
// inside an assertion (e.g., `LX_ASSERT (flag = false)`) still triggers
// `-Wparentheses`.

#define LX_ASSERT(x)                                                          \
  do                                                                          \
    {                                                                         \
      if (x) [[likely]]                                                       \
        {                                                                     \
        }                                                                     \
      else                                                                    \
        {                                                                     \
          lume_assert_fail (__FILE__, __LINE__, #x);                          \
        }                                                                     \
    }                                                                         \
  while (0)

#define LX_ASSERT_MSG(x, msg, ...)                                            \
  do                                                                          \
    {                                                                         \
      if (x) [[likely]]                                                       \
        {                                                                     \
        }                                                                     \
      else                                                                    \
        {                                                                     \
          lume_assert_fail_msg (__FILE__, __LINE__, #x, (msg),                \
                                ##__VA_ARGS__);                               \
        }                                                                     \
    }                                                                         \
  while (0)

#define LX_DEBUG_ASSERT(x)                                                    \
  do                                                                          \
    {                                                                         \
      if constexpr (LX_DEBUG_ASSERT_IMPLEMENTED)                              \
        {                                                                     \
          if (x) [[likely]]                                                   \
            {                                                                 \
            }                                                                 \
          else                                                                \
            {                                                                 \
              lume_assert_fail (__FILE__, __LINE__, #x);                      \
            }                                                                 \
        }                                                                     \
    }                                                                         \
  while (0)

#define LX_DEBUG_ASSERT_MSG(x, msg, ...)                                      \
  do                                                                          \
    {                                                                         \
      if constexpr (LX_DEBUG_ASSERT_IMPLEMENTED)                              \
        {                                                                     \
          if (x) [[likely]]                                                   \
            {                                                                 \
            }                                                                 \
          else                                                                \
            {                                                                 \
              lume_assert_fail_msg (__FILE__, __LINE__, #x, (msg),            \
                                    ##__VA_ARGS__);                           \
            }                                                                 \
        }                                                                     \
    }                                                                         \
  while (0)

#else // !__cplusplus

#define LX_ASSERT(x)                                                          \
  do                                                                          \
    {                                                                         \
      if (__builtin_expect (!(x), 0))                                         \
        {                                                                     \
          lume_assert_fail (__FILE__, __LINE__, #x);                          \
        }                                                                     \
    }                                                                         \
  while (0)

#define LX_ASSERT_MSG(x, msg, ...)                                            \
  do                                                                          \
    {                                                                         \
      if (__builtin_expect (!(x), 0))                                         \
        {                                                                     \
          lume_assert_fail_msg (__FILE__, __LINE__, #x, (msg),                \
                                ##__VA_ARGS__);                               \
        }                                                                     \
    }                                                                         \
  while (0)

#define LX_DEBUG_ASSERT(x)                                                    \
  do                                                                          \
    {                                                                         \
      if (LX_DEBUG_ASSERT_IMPLEMENTED && __builtin_expect (!(x), 0))          \
        {                                                                     \
          lume_assert_fail (__FILE__, __LINE__, #x);                          \
        }                                                                     \
    }                                                                         \
  while (0)

#define LX_DEBUG_ASSERT_MSG(x, msg, ...)                                      \
  do                                                                          \
    {                                                                         \
      if (LX_DEBUG_ASSERT_IMPLEMENTED && __builtin_expect (!(x), 0))          \
        {                                                                     \
          lume_assert_fail_msg (__FILE__, __LINE__, #x, (msg),                \
                                ##__VA_ARGS__);                               \
        }                                                                     \
    }                                                                         \
  while (0)

#endif // __cplusplus

#if LX_DEBUG_ASSERT_IMPLEMENTED
#define LX_DEBUG_ASSERT_COND(x) LX_DEBUG_ASSERT (x)
#define LX_DEBUG_ASSERT_MSG_COND(x, msg, ...)                                 \
  LX_DEBUG_ASSERT_MSG (x, (msg), ##__VA_ARGS__)
#else
#define LX_DEBUG_ASSERT_COND(x)                                               \
  do                                                                          \
    {                                                                         \
    }                                                                         \
  while (0)
#define LX_DEBUG_ASSERT_MSG_COND(x, msg, ...)                                 \
  do                                                                          \
    {                                                                         \
    }                                                                         \
  while (0)
#endif

#endif // LUME_ASSERT_H
