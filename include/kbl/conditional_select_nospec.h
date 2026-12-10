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

#ifndef KBL_CONDITIONAL_SELECT_NOSPEC_H
#define KBL_CONDITIONAL_SELECT_NOSPEC_H

#include <stddef.h>

namespace kbl
{

// conditional_select_nospec_*() returns one of its two integral arguments
// based on a comparison of |x| and |y|, like a ternary expression.  Branchless
// sequences on each supported architecture enforce that selection even in
// wrong-path execution, mitigating Spectre V1 conditional-selection bypass.
//
// Use:
// conditional_select_nospec_eq() returns |a| if |x| == |y|, |b| otherwise.
// conditional_select_nospec_lt() returns |a| if |x| < |y|, |b| otherwise.
// It does so even in wrong-path speculative executions.
//
// Example (susceptible to bounds check bypass / Spectre V1):
// 1: thing *lookup4 (size_t index, uint64_t stamp) {
// 2:   size_t safe_index = index & 0xff;
// 4:   thing *const entry = &table[safe_index];
// 5:   return (entry->stamp == stamp) ? entry : nullptr;
// 6: }
//
// Hostile code can cause the ternary expression at line 5 to return |entry|
// even if entry->stamp != stamp in wrong-path speculative execution.  If
// dependent code uses values derived from |entry| to look up values in other
// data structures, the lookup cache side effects may be observable and allow
// hostile code to infer values in a structure that it should not have had
// access to.
//
// Converted:
// 1: thing *lookup4 (size_t index, uint64_t stamp) {
// 2:   size_t safe_index = index & 0xff;
// 3:   thing *const entry = &table[safe_index];
// 4:   size_t selected = kbl::conditional_select_nospec_eq (
//        entry->stamp, stamp, reinterpret_cast<size_t> (entry), 0);
//      return reinterpret_cast<thing *> (selected);
// 5: }
//
// To avoid Spectre V1-style attacks, a caller must also avoid branching on
// the return value of conditional_select_nospec_eq/lt; it may do so by using a
// safe object for |b|; it may also be able to use nullptr if AARCH64 PAN /
// x86-64 SMAP are available.
// The API selects size_t values, so pointer selections require the explicit
// integer/pointer conversions shown above on the supported 64-bit targets.
#if defined(__aarch64__)
// (x == y) ? a : b
inline size_t
conditional_select_nospec_eq (size_t x, size_t y, size_t a, size_t b)
{
  size_t select;

  // Use a conditional select and a CSDB barrier to enforce selection.
  // See "Cache Speculation Side-channels" whitepaper, section "Software
  // Mitigation".
  // "" The combination of both a conditional select/conditional move and the
  // new barrier are sufficient to address this problem on ALL Arm
  // implementations... ""
  asm ("cmp %1, %2\n"
       "csel %0, %3, %4, eq\n"
       "csdb\n"
       : "=r"(select)
       : "r"(x), "r"(y), "r"(a), "r"(b)
       : "cc");

  return select;
}

// (x < y) ? a : b
inline size_t
conditional_select_nospec_lt (size_t x, size_t y, size_t a, size_t b)
{
  size_t select;

  asm ("cmp %1, %2\n"
       "csel %0, %3, %4, lo\n"
       "csdb\n"
       : "=r"(select)
       : "r"(x), "r"(y), "r"(a), "r"(b)
       : "cc");

  return select;
}

#elif defined(__x86_64__)

// (x == y) ? a : b
inline size_t
conditional_select_nospec_eq (size_t x, size_t y, size_t a, size_t b)
{
  size_t select = a;

  // Use a test / conditional move to select between |a| and |b|.
  // The conditional move has a data dependency on the result of a TEST
  // instruction and cannot execute until the comparison is resolved.
  // See "Software Techniques for Managing Speculation on AMD Processors",
  // Mitigation V1-2.
  // See "Analyzing potential bounds check bypass vulnerabilities", Revision
  // 002, Section 5.2 Bounds clipping.
  __asm__ ("cmp %1, %2\n"
           "cmovnz %3, %0\n"
           : "+r"(select)
           : "r"(x), "r"(y), "r"(b)
           : "cc");

  return select;
}

// (x < y) ? a : b
inline size_t
conditional_select_nospec_lt (size_t x, size_t y, size_t a, size_t b)
{
  size_t select = a;

  __asm__ ("cmp %2, %1\n"
           "cmovae %3, %0\n"
           : "+r"(select)
           : "r"(x), "r"(y), "r"(b)
           : "cc");

  return select;
}

#elif defined(__riscv)

// No mitigations defined for RISC-V.

inline size_t
conditional_select_nospec_eq (size_t x, size_t y, size_t a, size_t b)
{
  return x == y ? a : b;
}

inline size_t
conditional_select_nospec_lt (size_t x, size_t y, size_t a, size_t b)
{
  return x < y ? a : b;
}

#else
#error "Provide implementations of conditional_select for your ARCH here"
#endif

} // namespace kbl

#endif // KBL_CONDITIONAL_SELECT_NOSPEC_H
