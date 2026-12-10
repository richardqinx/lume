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
 * Adapted from Fuchsia Zircon's zircon/compiler.h (BSD-style license).
 */
// Compiler extension macros shared across C, C++, and assembly kernel code.

#ifndef LUME_COMPILER_H
#define LUME_COMPILER_H

#if !defined(__GNUC__) && !defined(__clang__)
#error "Unsupported compiler: Lume requires GCC or Clang."
#endif

#ifndef __ASSEMBLER__

// C/C++ header linkage guards.
#ifdef __cplusplus
#define LX_BEGIN_CDECLS                                                       \
  extern "C"                                                                  \
  {
#define LX_END_CDECLS }
#else
#define LX_BEGIN_CDECLS
#define LX_END_CDECLS
#endif

// Function and data attributes.
#define LX_NO_INLINE __attribute__ ((__noinline__))
#define LX_ALWAYS_INLINE __attribute__ ((__always_inline__))
#define LX_NO_RETURN __attribute__ ((__noreturn__))
#define LX_PACKED __attribute__ ((__packed__))
#define LX_ALIGNED(x) __attribute__ ((__aligned__ (x)))
#define LX_SECTION(x) __attribute__ ((__section__ (x)))
#define LX_USED __attribute__ ((__used__))
#define LX_WEAK __attribute__ ((__weak__))
#define LX_ALIAS(x) __attribute__ ((__alias__ (x)))
#define LX_WEAK_ALIAS(x) __attribute__ ((__weak__, __alias__ (x)))
#define LX_PURE __attribute__ ((__pure__))
#define LX_CONST __attribute__ ((__const__))
#define LX_LEAF __attribute__ ((__leaf__))
#define LX_NONNULL(n) __attribute__ ((__nonnull__ n))
#define LX_DEPRECATED __attribute__ ((__deprecated__))
#define LX_PRINTF_FORMAT(fmt, args)                                           \
  __attribute__ ((__format__ (__printf__, fmt, args)))
#define LX_SCANF_FORMAT(fmt, args)                                            \
  __attribute__ ((__format__ (__scanf__, fmt, args)))
#define LX_NO_SANITIZE_ADDRESS __attribute__ ((__no_sanitize_address__))

#if defined(__clang__)
#define LX_UNINITIALIZED __attribute__ ((__uninitialized__))
#define LX_ANALYZER_CREATE_SINK __attribute__ ((__analyzer_noreturn__))
#define LX_FLAG_ENUM __attribute__ ((__flag_enum__))
#define LX_EXTERNALLY_VISIBLE
#else
#define LX_UNINITIALIZED
#define LX_ANALYZER_CREATE_SINK
#define LX_FLAG_ENUM
#define LX_EXTERNALLY_VISIBLE __attribute__ ((__externally_visible__))
#endif

// Branch prediction hints (for C code and expression-level hints; C++
// statements should prefer [[likely]] / [[unlikely]]).
#define LX_LIKELY(x) __builtin_expect (!!(x), 1)
#define LX_UNLIKELY(x) __builtin_expect (!!(x), 0)

// Compiler builtins and memory barrier.
#define LX_UNREACHABLE() __builtin_unreachable ()
#define LX_IS_CONSTANT(x) __builtin_constant_p (x)
#define LX_GET_CALLER() __builtin_return_address (0)
#define LX_GET_FRAME() __builtin_frame_address (0)
#define LX_BARRIER() __asm__ __volatile__ ("" ::: "memory")

#endif // !__ASSEMBLER__

#endif // LUME_COMPILER_H
