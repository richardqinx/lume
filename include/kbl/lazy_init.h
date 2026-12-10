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

namespace detail
{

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

enum class lazy_init_check
{
  NONE,
  BASIC,
  ATOMIC,
};

enum class lazy_init_destructor
{
  DISABLED,
  ENABLED,
};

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

  template <typename... Args>
  T &
  initialize (Args &&...args)
  {
    lazy_init_access::initialize (m_storage.get_address (),
                                  ktl::forward<Args> (args)...);
    return *m_storage;
  }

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
  detail::lazy_init_storage<T> m_storage;
};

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

  [[nodiscard]] bool
  is_initialized () const noexcept
  {
    return m_initialized;
  }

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
  bool m_initialized = false;
};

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

  [[nodiscard]] bool
  is_initialized () const noexcept
  {
    return m_state.load (ktl::memory_order_acquire) == STATE_INITIALIZED;
  }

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
