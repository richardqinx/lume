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

#ifndef KBL_NULL_LOCK_H
#define KBL_NULL_LOCK_H

#include <lume/thread_annotations.h>

namespace kbl
{

// Notes about class null_lock
//
// null_lock is a stub class which exposes the same API as a mutex, but does
// nothing (it neither allocates nor locks).  It may be used with templated
// utility classes whose locking behavior is determined by passing a lock class
// type as a template parameter to get a no-locking behavior.
class TA_CAP ("mutex") null_lock
{
public:
  constexpr null_lock () = default;
  void
  acquire () TA_ACQ ()
  {
  }
  void
  release () TA_REL ()
  {
  }
};

} // namespace kbl

#endif // KBL_NULL_LOCK_H
