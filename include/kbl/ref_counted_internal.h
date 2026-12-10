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
// Internal atomic reference-counting base with adoption validation.
// Adapted from Zircon's fbl/ref_counted_internal.h.

#ifndef KBL_REF_COUNTED_INTERNAL_H
#define KBL_REF_COUNTED_INTERNAL_H

#include <stdint.h>

#include <ktl/atomic.h>
#include <lume/assert.h>

namespace kbl
{
namespace detail
{

// Adoption validation helps detect double adoption, add_ref/release before
// adoption, and wrapping a raw pointer to an object whose lifetime has ended.
// The sentinel also offers limited detection of otherwise invalid pointers.
template <bool EnableAdoptionValidator> class ref_counted_base
{
protected:
  constexpr ref_counted_base () noexcept : m_ref_count (PRE_ADOPT_SENTINEL) {}

  ~ref_counted_base ()
  {
    if constexpr (EnableAdoptionValidator)
      {
        // Reset back to pre-adopt sentinel to catch use-after-free.
        // Restoring the sentinel also improves detection when translation
        // units disagree about the enabled debug/validation configuration.
        m_ref_count.store (PRE_ADOPT_SENTINEL, ktl::memory_order_release);
      }
  }

  void
  add_ref () const noexcept
  {
    const int32_t rc = m_ref_count.fetch_add (1, ktl::memory_order_relaxed);
    // The checked count must already be positive.  Calling add_ref before
    // adoption, or after the count reached zero but before destruction,
    // violates this condition.  Constructing ref_ptr<T> from such a raw
    // pointer is equally invalid because that constructor calls add_ref.
    //
    // Keep LX_ASSERT rather than LX_DEBUG_ASSERT here: the template argument
    // determines whether validation is compiled in.  An explicitly enabled
    // validator must still diagnose misuse in a non-debug build.
    if constexpr (EnableAdoptionValidator)
      {
        LX_ASSERT_MSG (rc >= 1, "ref_count %d (0x%08x) < 1\n", rc,
                       static_cast<uint32_t> (rc));
      }
  }

  // Returns true when the caller dropped the final reference and must destroy
  // or recycle the object.  The release fetch_sub paired with the acquire
  // fence on the final decrement ensures all prior accesses happen-before
  // destruction.
  // In particular, the final release must synchronize with the preceding
  // decrements in the counter's modification order, not merely update a count.
  [[nodiscard]] bool
  release () const noexcept
  {
    // ---- Release/acquire ordering of the decrement and final fence ----
    //
    // All accesses through owned references must happen before destruction
    // after the final reference is dropped.  The release decrement and final
    // acquire fence below together provide that synchronization.
    //
    // Example 1: correct when ref_ptr provides the synchronization.
    // allocate_value returns a successfully constructed object.  The helper
    // run_two_threads_and_join represents the execution environment's thread
    // creation/join operations, not an additional KBL API.
    //
    //   class value : public kbl::ref_counted<value>
    //   {
    //   public:
    //     explicit value (int v) : m_value (v) {}
    //     int get () const { return m_value; }
    //
    //   private:
    //     const int m_value;
    //   };
    //
    //   void example (int v)
    //   {
    //     kbl::ref_ptr<value> p1 = kbl::adopt_ref (allocate_value (v));
    //     kbl::ref_ptr<value> p2 = p1;
    //     int v1 = 0;
    //     int v2 = 0;
    //
    //     auto thread1 = [&p1, &v1] ()
    //       {
    //         v1 = p1->get ();
    //         p1.reset ();
    //       };
    //     auto thread2 = [&p2, &v2] ()
    //       {
    //         v2 = p2->get ();
    //         p2.reset ();
    //       };
    //
    //     run_two_threads_and_join (thread1, thread2);
    //     printf ("sum is %d\n", v1 + v2);
    //   }
    //
    // Each thread observes the same object through its own ref_ptr and then
    // resets that pointer.  reset calls release and destroys/recycles the
    // object when release returns true.  For correctness, both observations
    // must happen before the release that authorizes destruction.
    //
    // Example 2: incorrect after inlining the pointer operations and removing
    // their synchronization.  allocate_int/destroy_int represent the caller's
    // matching allocation/destruction routines; assume allocation succeeds.
    //
    //   bool release_relaxed (ktl::atomic<int> &rc)
    //   {
    //     return rc.fetch_sub (1, ktl::memory_order_relaxed) == 1;
    //   }
    //
    //   void example_incorrect (int v)
    //   {
    //     const int *p = allocate_int (v);
    //     ktl::atomic<int> ref_count{ 2 };
    //     int v1 = 0;
    //     int v2 = 0;
    //
    //     auto thread1 = [&p, &ref_count, &v1] ()
    //       {
    //         v1 = *p;
    //         if (release_relaxed (ref_count))
    //           {
    //             destroy_int (p);
    //           }
    //       };
    //     auto thread2 = [&p, &ref_count, &v2] ()
    //       {
    //         v2 = *p;
    //         if (release_relaxed (ref_count))
    //           {
    //             destroy_int (p);
    //           }
    //       };
    //
    //     run_two_threads_and_join (thread1, thread2);
    //     printf ("sum is %d\n", v1 + v2);
    //   }
    //
    // Relaxed decrements do not order a thread's dereference against the
    // other thread's final destruction.  Compiler/hardware reordering can
    // expose the same problem as changing this sequence:
    //
    //   v1 = *p;
    //   if (release_relaxed (ref_count)) { destroy_int (p); }
    //
    // into this one:
    //
    //   bool should_destroy = release_relaxed (ref_count);
    //   v1 = *p;
    //   if (should_destroy) { destroy_int (p); }
    //
    // A thread can then destroy the object while the other still accesses it.
    // release calls must synchronize with one another to prevent this
    // use-after-free or a destructor racing with earlier object accesses.
    //
    // One solution is an acq_rel decrement.  Each decrement acquires from a
    // preceding release whose value it observes and releases its own prior
    // accesses to later decrements.
    //
    // The chosen solution uses a release decrement and an acquire fence only
    // on the final decrement.  The acquire is needed only by the thread
    // authorizing destruction; earlier decrements need not each acquire.
    // Atomic-to-fence synchronization through the counter's release sequence
    // ensures the final owner observes the preceding owners' accesses.
    //
    // These two approaches can have different costs on different machines.
    // Their relative performance can be revisited without weakening the
    // synchronization required before destruction.
    const int32_t rc = m_ref_count.fetch_sub (1, ktl::memory_order_release);
    // Diagnose release before adoption or more releases than owned references.
    // As in add_ref, the template option gates an always-on assertion so an
    // explicitly enabled validator remains effective in release builds.
    if constexpr (EnableAdoptionValidator)
      {
        LX_ASSERT_MSG (rc >= 1, "ref_count %d (0x%08x) < 1\n", rc,
                       static_cast<uint32_t> (rc));
      }

    if (rc == 1)
      {
        ktl::atomic_thread_fence (ktl::memory_order_acquire);
        return true;
      }

    return false;
  }

  // Observe whether the counter currently equals one.  This does not itself
  // acquire a reference or prevent a concurrent change in ownership.
  [[nodiscard]] bool
  is_last_reference () const noexcept
  {
    return m_ref_count.load (ktl::memory_order_seq_cst) == 1;
  }

  // Establish the first owned reference.  Validation accepts only the
  // pre-adopt sentinel, detecting double adoption as well as invalid lifetime
  // state.  Keep the assertion active whenever the validator is enabled.
  void
  adopt () const noexcept
  {
    if constexpr (EnableAdoptionValidator)
      {
        int32_t expected = PRE_ADOPT_SENTINEL;
        const bool ok = m_ref_count.compare_exchange_strong (
            expected, 1, ktl::memory_order_acq_rel, ktl::memory_order_acquire);
        LX_ASSERT_MSG (ok, "ref_count (0x%08x) != sentinel (0x%08x)\n",
                       static_cast<uint32_t> (expected),
                       static_cast<uint32_t> (PRE_ADOPT_SENTINEL));
      }
    else
      {
        m_ref_count.store (1, ktl::memory_order_release);
      }
  }

  // Current ref count for debugging purposes only.
  [[nodiscard]] int
  ref_count_debug () const noexcept
  {
    return m_ref_count.load (ktl::memory_order_relaxed);
  }

  // A negative int32_t sentinel, far from the nonnegative range under either
  // increment or decrement, combines adoption and lifetime checks.  Roughly
  // 0x40000000 unchecked operations (about one billion) would be needed to
  // move this invalid state back toward a plausible count.  Validation is a
  // misuse diagnostic, not permission to operate on an unadopted/dead object.
  static constexpr int32_t PRE_ADOPT_SENTINEL
      = static_cast<int32_t> (0xC0000000U);
  mutable ktl::atomic<int32_t> m_ref_count;
};

} // namespace detail
} // namespace kbl

#endif // KBL_REF_COUNTED_INTERNAL_H
