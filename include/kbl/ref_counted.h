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

template <typename T,
          bool EnableAdoptionValidator = LX_DEBUG_ASSERT_IMPLEMENTED>
class ref_counted : private detail::ref_counted_base<EnableAdoptionValidator>
{
public:
  constexpr ref_counted () noexcept = default;
  ~ref_counted () = default;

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
