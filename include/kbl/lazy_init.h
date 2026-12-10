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
// Explicit-lifetime static storage wrapper for kernel globals.
//
// Avoids .init_array global constructors and global destructor registration
// while providing zero-overhead static storage for kernel singletons.

#ifndef KBL_LAZY_INIT_H
#define KBL_LAZY_INIT_H

#include <ktl/atomic.h>
#include <ktl/new.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <stddef.h>
#include <stdint.h>

namespace kbl
{

// Wrapper for explicitly initialized globals.  Constructing the wrapper does
// not construct T, so callers control initialization order even across global
// objects and code running before ordinary global constructors.  The default
// policy checks initialization atomically and does not run T's destructor.
//
// T must be constructible by lazy_init_access, but its constructor need not be
// public.  A type can grant access as follows:
//
//   class foo
//   {
//     friend class kbl::lazy_init_access;
//     explicit foo (int arg);
//   };
//
//   constinit kbl::lazy_init<foo> global;
//   // During the appropriate bootstrap phase:
//   global.initialize (42);
//
// The wrapper does not serialize uses of T.  The check policy governs only
// initialization diagnostics/publication; T's normal synchronization rules
// still apply after construction.

namespace detail
{

// Trivial active union member used before T's lifetime begins.
struct lazy_init_empty
{
};

// Storage for trivially destructible T: keeps the union trivially destructible
// while preserving constexpr address retrieval.
template <typename T, bool = ktl::is_trivially_destructible_v<T>>
union lazy_init_storage
{
  constexpr lazy_init_storage () noexcept : dummy () {}
  ~lazy_init_storage () = default;

  [[nodiscard]] constexpr T &
  operator* () noexcept
  {
    return value;
  }

  [[nodiscard]] constexpr const T &
  operator* () const noexcept
  {
    return value;
  }

  [[nodiscard]] constexpr T *
  get_address () noexcept
  {
    return &value;
  }

  [[nodiscard]] constexpr const T *
  get_address () const noexcept
  {
    return &value;
  }

  lazy_init_empty dummy;
  T value;
};

// Storage for non-trivially destructible T: empty destructor suppresses T's
// destructor while preserving constexpr address retrieval.  Kernel builds pass
// -fno-use-cxa-atexit (and -fno-c++-static-destructors under Clang) so global
// lazy_init instances never register exit destructors.
template <typename T> union lazy_init_storage<T, false>
{
  constexpr lazy_init_storage () noexcept : dummy () {}
  ~lazy_init_storage () {}

  [[nodiscard]] constexpr T &
  operator* () noexcept
  {
    return value;
  }

  [[nodiscard]] constexpr const T &
  operator* () const noexcept
  {
    return value;
  }

  [[nodiscard]] constexpr T *
  get_address () noexcept
  {
    return &value;
  }

  [[nodiscard]] constexpr const T *
  get_address () const noexcept
  {
    return &value;
  }

  lazy_init_empty dummy;
  T value;
};

} // namespace detail

// Initialization consistency policy; unlike upstream's build-selected default,
// Lume's default is explicitly ATOMIC.
enum class lazy_init_check
{
  // No checks or synchronization: the caller owns every lifetime precondition.
  NONE,
  // Non-atomic guard; callers must serialize initialization and visibility.
  BASIC,
  // Atomic guard diagnoses competing initialization attempts and publishes T
  // with release/acquire ordering.  Access during construction still asserts
  // rather than waiting for another initializer to finish.
  ATOMIC,
};

// Destruction policy.  DISABLED is the normal kernel-global setting and never
// invokes T's destructor.  ENABLED requires a checked mode, destroys T only
// when initialized, and requires the caller to exclude concurrent users during
// wrapper destruction.  Destructor-registration compiler rules still apply.
enum class lazy_init_destructor
{
  DISABLED,
  ENABLED,
};

// Access bridge for types with private/protected constructors.
class lazy_init_access
{
public:
  // Types with non-public constructors must friend lazy_init_access.
  template <typename T, typename... Args>
  static void
  initialize (T *storage, Args &&...args)
  {
    ::new (static_cast<void *> (storage)) T (ktl::forward<Args> (args)...);
  }
};

template <typename T, lazy_init_check Check = lazy_init_check::ATOMIC,
          lazy_init_destructor Destructor = lazy_init_destructor::DISABLED>
class lazy_init;

// Unchecked specialization: initialization and publication are entirely the
// caller's responsibility.  No guard storage is present.
template <typename T>
class lazy_init<T, lazy_init_check::NONE, lazy_init_destructor::DISABLED>
{
public:
  constexpr lazy_init () noexcept = default;
  ~lazy_init () = default;

  lazy_init (const lazy_init &) = delete;
  lazy_init &operator= (const lazy_init &) = delete;
  lazy_init (lazy_init &&) = delete;
  lazy_init &operator= (lazy_init &&) = delete;

  // Construct T in place and return it.  Initialization must not have already
  // occurred; there is no runtime guard to diagnose a duplicate call.
  template <typename... Args>
  T &
  initialize (Args &&...args)
  {
    lazy_init_access::initialize (m_storage.get_address (),
                                  ktl::forward<Args> (args)...);
    return *m_storage;
  }

  // Borrow the initialized object.  The caller must establish construction
  // and the visibility of its effects before either get overload is used.
  [[nodiscard]] T &
  get () noexcept
  {
    return *m_storage;
  }

  [[nodiscard]] const T &
  get () const noexcept
  {
    return *m_storage;
  }

  // Obtain the storage address without any consistency check, including in
  // constant expressions.  The pointer alone neither begins T's lifetime nor
  // permits access before initialize; use it cautiously.
  [[nodiscard]] constexpr T *
  get_address_unchecked () noexcept
  {
    return m_storage.get_address ();
  }

  [[nodiscard]] constexpr const T *
  get_address_unchecked () const noexcept
  {
    return m_storage.get_address ();
  }

  // Pointer/reference access has the same preconditions as get ().
  [[nodiscard]] T *
  operator->() noexcept
  {
    return &get ();
  }

  [[nodiscard]] const T *
  operator->() const noexcept
  {
    return &get ();
  }

  [[nodiscard]] T &
  operator* () noexcept
  {
    return get ();
  }

  [[nodiscard]] const T &
  operator* () const noexcept
  {
    return get ();
  }

private:
  // Aligned storage with no implicit construction or destruction of T.
  detail::lazy_init_storage<T> m_storage;
};

// Basic checks do not supply synchronization or memory barriers.  Callers
// must serialize both construction and accesses to the non-atomic guard.
template <typename T>
class lazy_init<T, lazy_init_check::BASIC, lazy_init_destructor::DISABLED>
{
public:
  constexpr lazy_init () noexcept = default;
  ~lazy_init () = default;

  lazy_init (const lazy_init &) = delete;
  lazy_init &operator= (const lazy_init &) = delete;
  lazy_init (lazy_init &&) = delete;
  lazy_init &operator= (lazy_init &&) = delete;

  // Construct T, assert that this is the first initialization, and return it.
  // The initialized flag is set only after T's constructor completes.
  template <typename... Args>
  T &
  initialize (Args &&...args)
  {
    LX_ASSERT_MSG (!m_initialized, "lazy_init: duplicate initialization");
    lazy_init_access::initialize (m_storage.get_address (),
                                  ktl::forward<Args> (args)...);
    m_initialized = true;
    return *m_storage;
  }

  // Inspect the non-atomic guard under the caller's synchronization.
  [[nodiscard]] bool
  is_initialized () const noexcept
  {
    return m_initialized;
  }

  // Assert initialization and borrow T.  The caller, not this basic check,
  // must ensure that construction's effects are visible.
  [[nodiscard]] T &
  get () noexcept
  {
    assert_initialized ();
    return *m_storage;
  }

  [[nodiscard]] const T &
  get () const noexcept
  {
    assert_initialized ();
    return *m_storage;
  }

  // Return the storage address without checking the guard.  This is useful
  // for constant address expressions but does not authorize premature access.
  [[nodiscard]] constexpr T *
  get_address_unchecked () noexcept
  {
    return m_storage.get_address ();
  }

  [[nodiscard]] constexpr const T *
  get_address_unchecked () const noexcept
  {
    return m_storage.get_address ();
  }

  // Pointer/reference access delegates to the same checked get operation.
  [[nodiscard]] T *
  operator->() noexcept
  {
    return &get ();
  }

  [[nodiscard]] const T *
  operator->() const noexcept
  {
    return &get ();
  }

  [[nodiscard]] T &
  operator* () noexcept
  {
    return get ();
  }

  [[nodiscard]] const T &
  operator* () const noexcept
  {
    return get ();
  }

private:
  void
  assert_initialized () const noexcept
  {
    LX_ASSERT_MSG (m_initialized, "lazy_init: accessed before initialization");
  }

  detail::lazy_init_storage<T> m_storage;
  // Detect duplicate initialization and access before initialization.
  bool m_initialized = false;
};

// Atomic checks remain consistent when initialization attempts race.  The
// successful initializer publishes completed construction with release;
// checked access acquires that publication before exposing the object.
template <typename T>
class lazy_init<T, lazy_init_check::ATOMIC, lazy_init_destructor::DISABLED>
{
public:
  constexpr lazy_init () noexcept = default;
  ~lazy_init () = default;

  lazy_init (const lazy_init &) = delete;
  lazy_init &operator= (const lazy_init &) = delete;
  lazy_init (lazy_init &&) = delete;
  lazy_init &operator= (lazy_init &&) = delete;

  // Claim initialization once, construct T, publish it, and return it.
  // A competing/repeated initializer asserts rather than waiting or retrying
  // construction.  The intermediate state detects access during construction.
  template <typename... Args>
  T &
  initialize (Args &&...args)
  {
    uint32_t expected = STATE_UNINITIALIZED;
    const bool won = m_state.compare_exchange_strong (
        expected, STATE_INITIALIZING, ktl::memory_order_relaxed);
    LX_ASSERT_MSG (won, "lazy_init: duplicate initialization");

    lazy_init_access::initialize (m_storage.get_address (),
                                  ktl::forward<Args> (args)...);
    m_state.store (STATE_INITIALIZED, ktl::memory_order_release);
    return *m_storage;
  }

  // Acquire completed initialization when true; false includes both never
  // initialized and currently constructing states.
  [[nodiscard]] bool
  is_initialized () const noexcept
  {
    return m_state.load (ktl::memory_order_acquire) == STATE_INITIALIZED;
  }

  // Assert completed initialization and acquire its effects before access.
  [[nodiscard]] T &
  get () noexcept
  {
    assert_initialized ();
    return *m_storage;
  }

  [[nodiscard]] const T &
  get () const noexcept
  {
    assert_initialized ();
    return *m_storage;
  }

  // Pointer/reference access has the same acquired initialization check.
  [[nodiscard]] T *
  operator->() noexcept
  {
    return &get ();
  }

  [[nodiscard]] const T *
  operator->() const noexcept
  {
    return &get ();
  }

  [[nodiscard]] T &
  operator* () noexcept
  {
    return get ();
  }

  [[nodiscard]] const T &
  operator* () const noexcept
  {
    return get ();
  }

  // As in every specialization, this bypasses initialization checks and
  // publication.  It provides an address, not permission to dereference T.
  [[nodiscard]] constexpr T *
  get_address_unchecked () noexcept
  {
    return m_storage.get_address ();
  }

  [[nodiscard]] constexpr const T *
  get_address_unchecked () const noexcept
  {
    return m_storage.get_address ();
  }

private:
  // Only initialization is tracked; destruction is not a concurrent protocol.
  static constexpr uint32_t STATE_UNINITIALIZED = 0;
  static constexpr uint32_t STATE_INITIALIZING = 1;
  static constexpr uint32_t STATE_INITIALIZED = 2;

  void
  assert_initialized () const noexcept
  {
    LX_ASSERT_MSG (m_state.load (ktl::memory_order_acquire)
                       == STATE_INITIALIZED,
                   "lazy_init: accessed before initialization");
  }

  detail::lazy_init_storage<T> m_storage;
  ktl::atomic<uint32_t> m_state{ STATE_UNINITIALIZED };
};

// Opt-in destruction specialization.  Reuse the checked initialization
// implementation and destroy the wrapped object only if construction finished.
// Unlike the upstream variant, an uninitialized wrapper does not assert during
// destruction.  The unchecked NONE mode has no ENABLED specialization.
template <typename T, lazy_init_check Check>
  requires (Check != lazy_init_check::NONE)
class lazy_init<T, Check, lazy_init_destructor::ENABLED>
    : public lazy_init<T, Check, lazy_init_destructor::DISABLED>
{
  using base = lazy_init<T, Check, lazy_init_destructor::DISABLED>;

public:
  using base::base;

  ~lazy_init ()
  {
    if (this->is_initialized ())
      {
        this->get ().~T ();
      }
  }
};

} // namespace kbl

#endif // KBL_LAZY_INIT_H
