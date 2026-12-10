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
 * Adapted from Fuchsia Zircon's fbl/ref_counted_upgradeable.h (BSD-style
 * license).
 */
// Intrusive atomic reference-counted base supporting weak-to-strong upgrade.

#ifndef KBL_REF_COUNTED_UPGRADEABLE_H
#define KBL_REF_COUNTED_UPGRADEABLE_H

#include <kbl/ref_counted_internal.h>
#include <kbl/ref_ptr.h>
#include <ktl/atomic.h>
#include <lume/assert.h>
#include <lume/thread_annotations.h>

namespace kbl
{
namespace detail
{

// Weak-like upgrade support for a lock-protected raw pointer.  This is for
// the specific lifetime pattern documented at make_ref_ptr_upgrade_from_raw,
// not an independently allocated weak-pointer/control-block implementation.
template <bool EnableAdoptionValidator>
class ref_counted_upgradeable_base
    : public ref_counted_base<EnableAdoptionValidator>
{
public:
  constexpr ref_counted_upgradeable_base () noexcept = default;
  ~ref_counted_upgradeable_base () = default;

  // The ownership counter may not be copied, assigned, or moved.
  ref_counted_upgradeable_base (const ref_counted_upgradeable_base &) = delete;
  ref_counted_upgradeable_base &
  operator= (const ref_counted_upgradeable_base &) = delete;
  ref_counted_upgradeable_base (ref_counted_upgradeable_base &&) = delete;
  ref_counted_upgradeable_base &operator= (ref_counted_upgradeable_base &&)
      = delete;

  // Atomically increments the reference count only if it is currently > 0.
  // Returns false if the object has already reached refcount 0 (destructor
  // in progress) or has not yet been adopted (PRE_ADOPT_SENTINEL is negative).
  //
  // Callers must hold a lock that serializes raw-pointer removal in ~T() so
  // the memory of T cannot be reclaimed while this method executes.
  // Prefer make_ref_ptr_upgrade_from_raw, or the equivalent lock-protected
  // try_add_ref path.  compare_exchange updates old after a failed attempt,
  // so the retry loop needs no separate reload.
  [[nodiscard]] bool
  add_ref_maybe_in_destructor () const noexcept
  {
    int32_t old = this->m_ref_count.load (ktl::memory_order_acquire);
    do
      {
        if (old <= 0)
          {
            return false;
          }
      }
    while (!this->m_ref_count.compare_exchange_weak (
        old, old + 1, ktl::memory_order_acq_rel, ktl::memory_order_acquire));
    return true;
  }

  // Convenience alias matching Lume UVM design terminology.
  [[nodiscard]] bool
  try_add_ref () const noexcept
  {
    return add_ref_maybe_in_destructor ();
  }
};

} // namespace detail

// Variant of kbl::ref_counted<T> that allows safely upgrading a lock-protected
// raw pointer into kbl::ref_ptr<T> via make_ref_ptr_upgrade_from_raw (), even
// when another thread may have just dropped the last reference and entered
// ~T() (e.g., pmap::page_protect() upgrading pmap* under a PV bucket lock).
template <typename T,
          bool EnableAdoptionValidator = LX_DEBUG_ASSERT_IMPLEMENTED>
class ref_counted_upgradeable
    : private detail::ref_counted_upgradeable_base<EnableAdoptionValidator>
{
public:
  constexpr ref_counted_upgradeable () noexcept = default;
  ~ref_counted_upgradeable () = default;

  // Transfer references through ref_ptr, never by copying the object counter.
  ref_counted_upgradeable (const ref_counted_upgradeable &) = delete;
  ref_counted_upgradeable &operator= (const ref_counted_upgradeable &)
      = delete;
  ref_counted_upgradeable (ref_counted_upgradeable &&) = delete;
  ref_counted_upgradeable &operator= (ref_counted_upgradeable &&) = delete;

  using detail::ref_counted_base<EnableAdoptionValidator>::add_ref;
  using detail::ref_counted_base<EnableAdoptionValidator>::release;
  using detail::ref_counted_base<EnableAdoptionValidator>::is_last_reference;
  using detail::ref_counted_base<EnableAdoptionValidator>::adopt;
  using detail::ref_counted_base<EnableAdoptionValidator>::ref_count_debug;
  using detail::ref_counted_upgradeable_base<
      EnableAdoptionValidator>::add_ref_maybe_in_destructor;
  using detail::ref_counted_upgradeable_base<
      EnableAdoptionValidator>::try_add_ref;
};

// Upgrades a raw pointer `ptr` protected by `lock` into a strong ref_ptr<T>.
// Returns nullptr if `ptr` has already reached zero references and is being
// destroyed.  The same `lock` must be acquired by ~T() before unregistering
// `ptr` so the backing storage remains valid during the upgrade attempt.
// ptr must be non-null.  The caller checks an absent registered pointer before
// attempting this upgrade, while holding the same lock.
//
// This pattern avoids cycles between collaborating objects: one direction
// owns a strong reference while the other keeps a protected raw pointer.  The
// destructor removes that raw pointer under the lock before reclaiming the
// object.  An upgrade that beats the final release takes a strong reference
// which can be used after dropping the lock; one that loses returns null.
//
// For example, with the client's methods defined after both types are complete
// and receiver supplied by the application:
//
//   class client;
//
//   class holder : public kbl::ref_counted<holder>
//   {
//   public:
//     void add_client (client *c)
//     {
//       kbl::auto_lock guard (&m_lock);
//       m_client = c;
//     }
//
//     void remove_client ()
//     {
//       kbl::auto_lock guard (&m_lock);
//       m_client = nullptr;
//     }
//
//     void pass_client (receiver *target)
//     {
//       kbl::ref_ptr<client> strong;
//       {
//         kbl::auto_lock guard (&m_lock);
//         if (m_client != nullptr)
//           {
//             strong = kbl::make_ref_ptr_upgrade_from_raw (m_client, m_lock);
//           }
//       }
//
//       if (strong)
//         {
//           target->accept_client (ktl::move (strong));
//         }
//       else
//         {
//           target->on_no_client ();
//         }
//     }
//
//   private:
//     spin_lock m_lock;
//     client *m_client TA_GUARDED (m_lock) = nullptr;
//   };
//
//   class client : public kbl::ref_counted_upgradeable<client>
//   {
//   public:
//     explicit client (kbl::ref_ptr<holder> owner)
//         : m_holder (ktl::move (owner))
//     {
//       m_holder->add_client (this);
//     }
//
//     ~client () { m_holder->remove_client (); }
//
//   private:
//     kbl::ref_ptr<holder> m_holder;
//   };
//
// The receiver may retain the handed-off strong reference.  The holder's raw
// pointer alone never keeps client alive, so no strong-reference cycle forms.
template <typename T, typename LockCapability>
[[nodiscard]] inline ref_ptr<T>
make_ref_ptr_upgrade_from_raw (T *ptr,
                               [[maybe_unused]] const LockCapability &lock)
    TA_REQ (lock)
{
  if (!ptr->add_ref_maybe_in_destructor ())
    {
      return nullptr;
    }
  return import_from_raw_ptr (ptr);
}

} // namespace kbl

#endif // KBL_REF_COUNTED_UPGRADEABLE_H
