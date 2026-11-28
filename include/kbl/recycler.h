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
// Mix-in for customizing end-of-lifecycle recycling on managed pointers.
// Adapted from Zircon's fbl/recycler.h.

#ifndef KBL_RECYCLER_H
#define KBL_RECYCLER_H

#include <ktl/type_traits.h>
#include <lume/assert.h>

namespace kbl
{

// Default template rejects cv-qualified T with a clear diagnostic.
template <typename T, typename = void>
class recyclable
{
  static_assert (!ktl::is_same_v<T, T>,
                 "kbl::recyclable<T> must not specify cv-qualifiers for T; "
                 "derive from kbl::recyclable<Foo>, not "
                 "kbl::recyclable<const Foo>");
};

namespace detail
{

template <typename T>
inline constexpr bool has_kbl_recycle_v
    = ktl::is_base_of_v<::kbl::recyclable<ktl::remove_cv_t<T>>, T>;

template <typename T, typename = void>
struct recycler
{
  static inline void
  recycle (T *)
  {
    LX_ASSERT (false);
  }
};

template <typename T>
struct recycler<T, ktl::enable_if_t<has_kbl_recycle_v<T>>>
{
  static inline void
  recycle (T *ptr)
  {
    recyclable<ktl::remove_cv_t<T>>::kbl_recycle_thunk (
        const_cast<ktl::remove_cv_t<T> *> (ptr));
  }
};

} // namespace detail

template <typename T>
class recyclable<T, ktl::enable_if_t<ktl::is_same_v<ktl::remove_cv_t<T>, T>>>
{
private:
  friend struct ::kbl::detail::recycler<T>;
  friend struct ::kbl::detail::recycler<const T>;
  friend struct ::kbl::detail::recycler<volatile T>;
  friend struct ::kbl::detail::recycler<const volatile T>;

  static void
  kbl_recycle_thunk (T *ptr)
  {
    static_assert (ktl::is_same_v<decltype (&T::kbl_recycle),
                                  void (T::*) (void)>,
                   "kbl_recycle() must be a non-static member function with "
                   "signature 'void kbl_recycle()' visible to "
                   "kbl::recyclable<T>");
    ptr->kbl_recycle ();
  }
};

} // namespace kbl

#endif // KBL_RECYCLER_H
