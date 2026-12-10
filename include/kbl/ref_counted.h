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
// Intrusive atomic reference-counted base class with adoption validation.
// Adapted from Zircon's fbl/ref_counted.h.

#ifndef KBL_REF_COUNTED_H
#define KBL_REF_COUNTED_H

#include <kbl/ref_counted_internal.h>
#include <lume/assert.h>

namespace kbl
{

// Base class for an intrusively reference-counted object.  For example:
//
//   class handle : public kbl::ref_counted<handle>
//   {
//     // Handle data and operations go here.
//   };
//
// Adopt a newly constructed object, normally through kbl::adopt_ref, before
// manipulating its reference count.  Adoption establishes the initial owned
// reference with count 1.  Before adoption, the current implementation stores
// PRE_ADOPT_SENTINEL rather than an ordinary positive reference count.
// add_ref acquires another reference; release returns true when the count
// reaches zero and the caller must destroy or recycle the object.
//
// T makes each derived object's mix-in base a distinct type.  Without this
// parameter, unrelated object types could implicitly upcast to one common
// ref_counted base despite its non-virtual destructor.  The internal base
// cannot be used that way: its constructor and destructor are protected.
// EnableAdoptionValidator controls misuse diagnostics independently of the
// always-atomic reference-count operations.
template <typename T,
          bool EnableAdoptionValidator = LX_DEBUG_ASSERT_IMPLEMENTED>
class ref_counted : private detail::ref_counted_base<EnableAdoptionValidator>
{
public:
  constexpr ref_counted () noexcept = default;
  ~ref_counted () = default;

  // Reference-counted objects cannot copy, assign, or move their ownership
  // counter; copy or move the ref_ptr that owns a reference instead.
  ref_counted (const ref_counted &) = delete;
  ref_counted &operator= (const ref_counted &) = delete;
  ref_counted (ref_counted &&) = delete;
  ref_counted &operator= (ref_counted &&) = delete;

  using detail::ref_counted_base<EnableAdoptionValidator>::add_ref;
  using detail::ref_counted_base<EnableAdoptionValidator>::release;
  using detail::ref_counted_base<EnableAdoptionValidator>::is_last_reference;
  using detail::ref_counted_base<EnableAdoptionValidator>::adopt;
  using detail::ref_counted_base<EnableAdoptionValidator>::ref_count_debug;
};

} // namespace kbl

#endif // KBL_REF_COUNTED_H
