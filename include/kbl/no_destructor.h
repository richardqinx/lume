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
// Static-storage wrapper which intentionally never destroys its object.
//
// Adapted from Zircon's fbl/no_destructor.h for Lume's freestanding KTL.

#ifndef KBL_NO_DESTRUCTOR_H
#define KBL_NO_DESTRUCTOR_H

#include <ktl/byte.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <ktl/new.h>

namespace kbl
{

// The no_destructor<> class wraps another object type, preventing its
// destructor from running.
//
// The typical use case is defining static variables while preventing their
// destructors from being called at program exit:
//
//   object_type &
//   my_function ()
//   {
//     // Construct object_type lazily in static storage on first access.
//     // Lume callers must serialize first use, as described below.
//     static kbl::no_destructor<object_type> object (args);
//
//     // Use the allocated object.
//     object->foo = 1;
//     object->bar ();
//
//     // Because the object is allocated from static storage, it is safe
//     // to return references to the object from the function.
//     return *object;
//   }
//
// Ordinary C++ has synchronized function-local static initialization since
// C++11.  Lume builds with -fno-threadsafe-statics, so this example instead
// requires caller-provided serialization of first access.  no_destructor does
// not provide synchronization or remove T's construction side effects.
// For globals requiring explicit bootstrap construction, use kbl::lazy_init
// rather than introducing an automatic global dynamic initializer.
//
// Without kbl::no_destructor<>, object_type's destructor would be called at an
// unclear time at program termination.
//
// In contrast, using kbl::no_destructor results in the object surviving until
// program exit, avoiding potential ordering issues during program shutdown and
// reducing code bloat.
template <class T> class no_destructor
{
public:
  // Construct the underlying object T.
  template <typename... Args>
    requires ktl::is_constructible_v<T, Args...>
  explicit no_destructor (Args &&...args) noexcept (
      ktl::is_nothrow_constructible_v<T, Args...>)
  {
    ::new (static_cast<void *> (m_storage)) T (ktl::forward<Args> (args)...);
  }

  // Disable copy/move construction and assignment from kbl::no_destructor.
  no_destructor (const no_destructor &other) = delete;
  no_destructor &operator= (const no_destructor &other) = delete;
  no_destructor (no_destructor &&other) = delete;
  no_destructor &operator= (no_destructor &&other) = delete;

  // Allow copy/move construction from T.
  no_destructor (const T &value)
  {
    ::new (static_cast<void *> (m_storage)) T (value);
  }

  no_destructor (T &&value)
  {
    ::new (static_cast<void *> (m_storage)) T (ktl::move (value));
  }

  // Get the internal object.
  T *
  get ()
  {
    return reinterpret_cast<T *> (m_storage);
  }

  const T *
  get () const
  {
    return reinterpret_cast<const T *> (m_storage);
  }

  // Pointer syntax.
  T &
  operator* ()
  {
    return *get ();
  }

  T *
  operator->()
  {
    return get ();
  }

  const T &
  operator* () const
  {
    return *get ();
  }

  const T *
  operator->() const
  {
    return get ();
  }

private:
  alignas (T) ktl::byte m_storage[sizeof (T)];
};

} // namespace kbl

#endif // KBL_NO_DESTRUCTOR_H
