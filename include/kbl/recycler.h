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

// recyclable<T> lets a managed-pointer user control what happens when the
// pointer implementation decides that an object's lifetime has ended.
//
// A factory may hand out unique or reference-counted pointers but want to do
// something other than immediately running the destructor and freeing storage
// when the last owner releases an object.  Examples include:
//
//   1. Returning a reusable object to a private free list when constructing
//      and destroying it would be expensive.
//   2. Deferring destruction to a worker because the releasing context is
//      too high priority to pay the cost, or cannot perform cleanup at all.
//      For example, an IRQ-time release may require thread-context cleanup.
//   3. Retaining the object for some internal bookkeeping purpose.
//
// Derive T from recyclable<T> and implement a non-static void kbl_recycle ().
// T must have no cv-qualifiers, even when the pointers handed to callers do.
// The hook must be public or accessible through friendship with recyclable<T>.
//
// kbl::ref_ptr detects this mix-in and invokes the hook on final release.
// ktl::unique_ptr uses its supplied deleter: a factory using unique ownership
// must provide a recycling-aware deleter rather than expect default_delete to
// discover the hook automatically.
//
// For example, a factory handing out const foo objects can use the following
// shape.  destroy_foo denotes its allocator-specific destruction/reclamation
// routine; recycling itself may keep the existing object's lifetime intact.
//
//   class foo : public kbl::recyclable<foo>
//   {
//   public:
//     // Public object operations go here.
//
//   private:
//     friend class kbl::recyclable<foo>;
//
//     void kbl_recycle ()
//     {
//       if (should_recycle ())
//         {
//           do_recycle_stuff ();
//         }
//       else
//         {
//           destroy_foo (this);
//         }
//     }
//   };
//
// The intended entry point is a managed-pointer release.  A caller can also
// invoke kbl_recycle directly if it is accessible, but must honor the same
// ownership and lifetime conditions as that release path.

// Default template rejects cv-qualified T with a clear diagnostic.
// A definition rather than a forward declaration gives a useful diagnostic
// for recyclable<const foo>.  The dependent assertion is instantiated only
// when that unsupported specialization is actually used.
template <typename T, typename = void> class recyclable
{
  static_assert (!ktl::is_same_v<T, T>,
                 "kbl::recyclable<T> must not specify cv-qualifiers for T; "
                 "derive from kbl::recyclable<Foo>, not "
                 "kbl::recyclable<const Foo>");
};

namespace detail
{

// A type is recyclable when it derives from recyclable<remove_cv_t<T>>.
template <typename T>
inline constexpr bool has_kbl_recycle_v
    = ktl::is_base_of_v<::kbl::recyclable<ktl::remove_cv_t<T>>, T>;

// Friend helper permitted to invoke the private recycling thunk.  Although
// C++23 supports if constexpr at callers, this implementation retains the
// helper as the access boundary; its unsupported specialization must not run.
template <typename T, typename = void> struct recycler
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
  // All cv-forms can reach the same unqualified hook, so pointer users need
  // not remove qualifiers themselves to dispatch a recycling operation.
  friend struct ::kbl::detail::recycler<T>;
  friend struct ::kbl::detail::recycler<const T>;
  friend struct ::kbl::detail::recycler<volatile T>;
  friend struct ::kbl::detail::recycler<const volatile T>;

  static void
  kbl_recycle_thunk (T *ptr)
  {
    // Friendship exposes the hook without making it a public object method.
    // Enforce its exact non-static member signature before dispatching.
    static_assert (
        ktl::is_same_v<decltype (&T::kbl_recycle), void (T::*) (void)>,
        "kbl_recycle() must be a non-static member function with "
        "signature 'void kbl_recycle()' visible to "
        "kbl::recyclable<T>");
    ptr->kbl_recycle ();
  }
};

} // namespace kbl

#endif // KBL_RECYCLER_H
