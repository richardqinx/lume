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

#ifndef KBL_AUTO_LOCK_H
#define KBL_AUTO_LOCK_H

#include <kbl/null_lock.h>
#include <lume/thread_annotations.h>

namespace kbl
{

// Default auto_lock will accept any object which represents a "mutex"
// capability, and which supports an acquire/release interface.
template <typename T> class TA_SCOPED_CAP auto_lock
{
public:
  [[nodiscard]] explicit auto_lock (T *mutex) TA_ACQ (mutex) : m_mutex (mutex)
  {
    m_mutex->acquire ();
  }

  ~auto_lock () TA_REL () { release (); }

  // Early release the mutex before the object goes out of scope.
  void
  release () TA_REL ()
  {
    // In typical usage, this conditional will be optimized away so that
    // mutex->release () is called unconditionally.
    if (m_mutex != nullptr)
      {
        m_mutex->release ();
        m_mutex = nullptr;
      }
  }

  // A guard has one acquisition/release responsibility: no default
  // construction, copying, assignment, or movement is provided.
  auto_lock (const auto_lock &) = delete;
  auto_lock &operator= (const auto_lock &) = delete;
  auto_lock (auto_lock &&) = delete;
  auto_lock &operator= (auto_lock &&) = delete;

private:
  T *m_mutex;
};

// No-op specialization for kbl::null_lock.
template <> class TA_SCOPED_CAP auto_lock<::kbl::null_lock>
{
public:
  [[nodiscard]] explicit auto_lock ([[maybe_unused]] ::kbl::null_lock *mutex)
      TA_ACQ (mutex)
  {
  }

  ~auto_lock () TA_REL () {}

  void
  release () TA_REL ()
  {
  }

  // Keep the same noncopyable/nonmovable interface as the acquiring guard.
  auto_lock (const auto_lock &) = delete;
  auto_lock &operator= (const auto_lock &) = delete;
  auto_lock (auto_lock &&) = delete;
  auto_lock &operator= (auto_lock &&) = delete;
};

} // namespace kbl

#endif // KBL_AUTO_LOCK_H
