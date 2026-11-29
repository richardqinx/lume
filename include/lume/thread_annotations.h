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

#ifndef LUME_THREAD_ANNOTATIONS_H
#define LUME_THREAD_ANNOTATIONS_H

// This header defines thread annotation macros to be used throughout Lume
// outside of publicly exposed headers.

// The thread safety analysis system is documented at
// http://clang.llvm.org/docs/ThreadSafetyAnalysis.html.  The macros we use
// are:
//
// TA_CAP(x)                    |x| is the capability this type represents,
//                              e.g. "mutex".
// TA_GUARDED(x)                the annotated variable is guarded by the
//                              capability (e.g. lock) |x|
// TA_ACQ(x)                    function acquires the mutex |x|
// TA_ACQ_SHARED(x)             function acquires the mutex |x| for shared
//                              reading
// TA_ACQ_BEFORE(x)             Indicates that if both this mutex and mutex
//                              |x| are to be acquired, this mutex must be
//                              acquired before mutex |x|.
// TA_ACQ_AFTER(x)              Indicates that if both this mutex and mutex
//                              |x| are to be acquired, this mutex must be
//                              acquired after mutex |x|.
// TA_TRY_ACQ(bool, x)          function acquires the mutex |x| if the
//                              function returns |bool|
// TA_TRY_ACQ_SHARED(bool, x)   function acquires the mutex |x| for shared
//                              reading if the function returns |bool|
// TA_REL(x)                    function releases the mutex |x|
// TA_REL_SHARED(x)             function releases the shared for reading
//                              mutex |x|
// TA_ASSERT(x)                 function asserts that |x| is held
// TA_ASSERT_SHARED(x)          function asserts that |x| is held for shared
//                              reading
// TA_REQ(x)                    function requires that the caller hold the
//                              mutex |x|
// TA_REQ_SHARED(x)             function requires that the caller hold the
//                              mutex |x| for shared reading
// TA_EXCL(x)                   function requires that the caller not be
//                              holding the mutex |x|
// TA_RET_CAP(x)                function returns a reference to the mutex |x|
// TA_SCOPED_CAP type           represents a scoped or RAII-style wrapper around
//                              a capability
// TA_NO_THREAD_SAFETY_ANALYSIS function is excluded entirely from thread
//                              safety analysis

#ifdef __clang__
#define LX_THREAD_ANNOTATION(x) __attribute__ ((x))
#else
#define LX_THREAD_ANNOTATION(x)
#endif

#define TA_CAP(x) LX_THREAD_ANNOTATION (__capability__ (x))
#define TA_GUARDED(x) LX_THREAD_ANNOTATION (__guarded_by__ (x))
#define TA_ACQ(...) LX_THREAD_ANNOTATION (__acquire_capability__ (__VA_ARGS__))
#define TA_ACQ_SHARED(...)                                                    \
  LX_THREAD_ANNOTATION (__acquire_shared_capability__ (__VA_ARGS__))
#define TA_ACQ_BEFORE(...)                                                    \
  LX_THREAD_ANNOTATION (__acquired_before__ (__VA_ARGS__))
#define TA_ACQ_AFTER(...)                                                     \
  LX_THREAD_ANNOTATION (__acquired_after__ (__VA_ARGS__))
#define TA_TRY_ACQ(...)                                                       \
  LX_THREAD_ANNOTATION (__try_acquire_capability__ (__VA_ARGS__))
#define TA_TRY_ACQ_SHARED(...)                                                \
  LX_THREAD_ANNOTATION (__try_acquire_shared_capability__ (__VA_ARGS__))
#define TA_REL(...) LX_THREAD_ANNOTATION (__release_capability__ (__VA_ARGS__))
#define TA_REL_SHARED(...)                                                    \
  LX_THREAD_ANNOTATION (__release_shared_capability__ (__VA_ARGS__))
#define TA_ASSERT(...)                                                        \
  LX_THREAD_ANNOTATION (__assert_capability__ (__VA_ARGS__))
#define TA_ASSERT_SHARED(...)                                                 \
  LX_THREAD_ANNOTATION (__assert_shared_capability__ (__VA_ARGS__))
#define TA_REQ(...)                                                           \
  LX_THREAD_ANNOTATION (__requires_capability__ (__VA_ARGS__))
#define TA_REQ_SHARED(...)                                                    \
  LX_THREAD_ANNOTATION (__requires_shared_capability__ (__VA_ARGS__))
#define TA_EXCL(...) LX_THREAD_ANNOTATION (__locks_excluded__ (__VA_ARGS__))
#define TA_RET_CAP(x) LX_THREAD_ANNOTATION (__lock_returned__ (x))
#define TA_SCOPED_CAP LX_THREAD_ANNOTATION (__scoped_lockable__)
#define TA_NO_THREAD_SAFETY_ANALYSIS                                          \
  LX_THREAD_ANNOTATION (__no_thread_safety_analysis__)

#endif // LUME_THREAD_ANNOTATIONS_H
