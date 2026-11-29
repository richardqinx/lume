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

#ifndef KBL_CONFINE_ARRAY_INDEX_H
#define KBL_CONFINE_ARRAY_INDEX_H

#include <stddef.h>

namespace kbl
{

// confine_array_index () bounds-checks and sanitizes an array index safely in
// the presence of speculative execution information leak bugs such as Spectre
// V1.  confine_array_index () always returns a sanitized index, even in
// speculative-path execution.
//
// Callers need to combine confine_array_index () with a conventional bounds
// check; the bounds check will return any necessary errors in the
// nonspeculative path, confine_array_index () will confine indexes in the
// speculative path.
//
// Use:
// confine_array_index () returns |index|, if it is < size, or 0 if |index| is
// >= size.
//
// Example (may leak table1 contents):
//  1: int lookup3 (size_t index) {
//  2:   if (index >= table1_size) {
//  3:     return -1;
//  4:   }
//  5:   size_t index2 = table1[index];
//  6:   return table2[index2];
//  7: }
//
// Converted:
//
//  1: int lookup3 (size_t index) {
//  2:   if (index >= table1_size) {
//  3:     return -1;
//  4:   }
//  5:   size_t safe_index = kbl::confine_array_index (index, table1_size);
//  6:   size_t index2 = table1[safe_index];
//  7:   return table2[index2];
//  8: }

#if defined(__aarch64__)
inline size_t
confine_array_index (size_t index, size_t size)
{
  size_t safe_index;

  // Use a conditional select and a CSDB barrier to enforce validation of
  // |index|.
  // See "Cache Speculation Side-channels" whitepaper, section "Software
  // Mitigation".
  // "" The combination of both a conditional select/conditional move and the
  // new barrier are sufficient to address this problem on ALL Arm
  // implementations... ""
  asm (
      "cmp %1, %2\n"           // %1 holds the unsanitized index
      "csel %0, %1, xzr, lo\n" // Select index or zero based on carry (%1 within range)
      "csdb\n"
      : "=r"(safe_index)
      : "r"(index), "r"(size)
      : "cc");

  return safe_index;
}

#elif defined(__x86_64__)
inline size_t
confine_array_index (size_t index, size_t size)
{
  size_t safe_index = 0;

  // Use a conditional move to enforce validation of |index|.
  // The conditional move has a data dependency on the result of a comparison
  // and cannot execute until the comparison is resolved.
  // See "Software Techniques for Managing Speculation on AMD Processors",
  // Mitigation V1-2.
  // See "Analyzing potential bounds check bypass vulnerabilities", Revision
  // 002, Section 5.2 Bounds clipping.
  __asm__ ("cmp %1, %2\n"
           "cmova %1, %0\n" // Select between $0 and |index|
           : "+r"(safe_index)
           : "r"(index), "r"(size)
           : "cc");

  return safe_index;
}

#elif defined(__riscv)
inline size_t
confine_array_index (size_t index, size_t size)
{
  return index < size ? index : 0;
}

#else
#error "Provide an implementation of confine_array_index for your ARCH here"
#endif

} // namespace kbl

#endif // KBL_CONFINE_ARRAY_INDEX_H
