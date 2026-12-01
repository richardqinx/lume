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
// Minimal kernel panic and assertion failure backend.
//
// TODO: Integrate console output, SMP halt, and stack backtrace once printk
// and architecture halt hooks are implemented.

#include <ktl/detail/verbose_abort.h>
#include <lume/assert.h>

extern "C" void
lume_panic (const char *fmt, ...)
{
  (void)fmt;
  __builtin_trap ();
}

namespace ktl::detail
{

[[noreturn]] void
__ktl_verbose_abort (const char *format, ...) noexcept
{
  (void) format;
  lume_panic ("KTL fatal error");
}

} // namespace ktl::detail

namespace std
{

[[noreturn]] void
__glibcxx_assert_fail (const char *file, int line, const char *function,
                       const char *condition) noexcept
{
  (void) function;
  lume_assert_fail (file, line, condition);
}

} // namespace std

extern "C" void
lume_assert_fail (const char *file, int line, const char *expr)
{
  (void)file;
  (void)line;
  (void)expr;
  __builtin_trap ();
}

extern "C" void
lume_assert_fail_msg (const char *file, int line, const char *expr,
                      const char *fmt, ...)
{
  (void)file;
  (void)line;
  (void)expr;
  (void)fmt;
  __builtin_trap ();
}
