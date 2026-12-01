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
// Freestanding C++23 <atomic> subset for the Lume kernel.

#ifndef KTL_ATOMIC_H
#define KTL_ATOMIC_H

#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

enum class memory_order : int
{
  relaxed = __ATOMIC_RELAXED, // NOLINT(readability-identifier-naming)
  consume = __ATOMIC_CONSUME, // NOLINT(readability-identifier-naming)
  acquire = __ATOMIC_ACQUIRE, // NOLINT(readability-identifier-naming)
  release = __ATOMIC_RELEASE, // NOLINT(readability-identifier-naming)
  acq_rel = __ATOMIC_ACQ_REL, // NOLINT(readability-identifier-naming)
  seq_cst = __ATOMIC_SEQ_CST, // NOLINT(readability-identifier-naming)
};

inline constexpr memory_order memory_order_relaxed = memory_order::relaxed;
inline constexpr memory_order memory_order_consume = memory_order::consume;
inline constexpr memory_order memory_order_acquire = memory_order::acquire;
inline constexpr memory_order memory_order_release = memory_order::release;
inline constexpr memory_order memory_order_acq_rel = memory_order::acq_rel;
inline constexpr memory_order memory_order_seq_cst = memory_order::seq_cst;

namespace detail
{

constexpr int
to_builtin_order (memory_order order) noexcept
{
  return static_cast<int> (order);
}

constexpr memory_order
failure_order_for (memory_order success) noexcept
{
  if (success == memory_order::acq_rel)
    {
      return memory_order::acquire;
    }
  if (success == memory_order::release)
    {
      return memory_order::relaxed;
    }
  return success;
}

template <typename T>
inline constexpr size_t atomic_alignment_v
    = sizeof (T) > alignof (T) ? sizeof (T) : alignof (T);

template <typename T>
inline constexpr bool is_atomic_integral_v
    = is_integral_v<T> && !is_same_v<remove_cv_t<T>, bool>;

template <typename T>
inline constexpr bool is_atomic_object_pointer_v = false;

template <typename U>
inline constexpr bool is_atomic_object_pointer_v<U *>
    = !is_void_v<U> && !is_function_v<U>;

using ptrdiff_t = __PTRDIFF_TYPE__;

} // namespace detail

inline void
atomic_thread_fence (memory_order order) noexcept
{
  __atomic_thread_fence (detail::to_builtin_order (order));
}

inline void
atomic_signal_fence (memory_order order) noexcept
{
  __atomic_signal_fence (detail::to_builtin_order (order));
}

template <typename T>
class atomic
{
  static_assert (is_trivially_copyable_v<T>,
                 "ktl::atomic<T> requires a trivially copyable type");
  static_assert (is_copy_constructible_v<T> && is_move_constructible_v<T>
                     && is_copy_assignable_v<T> && is_move_assignable_v<T>,
                 "ktl::atomic<T> requires copyable and movable T");
  static_assert (__atomic_always_lock_free (sizeof (T), nullptr),
                 "ktl::atomic<T> must be always lock-free in the kernel");

public:
  using value_type = T;
  static constexpr bool is_always_lock_free
      = __atomic_always_lock_free (sizeof (T), nullptr);

  constexpr atomic () noexcept = default;
  constexpr atomic (T desired) noexcept : m_value (desired) {}

  atomic (const atomic &) = delete;
  atomic &operator= (const atomic &) = delete;

  [[nodiscard]] bool
  is_lock_free () const noexcept
  {
    return __atomic_is_lock_free (sizeof (T), &m_value);
  }

  void
  store (T desired, memory_order order = memory_order::seq_cst) noexcept
  {
    __atomic_store (&m_value, &desired, detail::to_builtin_order (order));
  }

  T
  operator= (T desired) noexcept
  {
    store (desired);
    return desired;
  }

  [[nodiscard]] T
  load (memory_order order = memory_order::seq_cst) const noexcept
  {
    alignas (T) unsigned char buf[sizeof (T)];
    T *out = reinterpret_cast<T *> (buf);
    __atomic_load (&m_value, out, detail::to_builtin_order (order));
    return *out;
  }

  operator T () const noexcept { return load (); }

  T
  exchange (T desired, memory_order order = memory_order::seq_cst) noexcept
  {
    alignas (T) unsigned char buf[sizeof (T)];
    T *out = reinterpret_cast<T *> (buf);
    __atomic_exchange (&m_value, &desired, out,
                       detail::to_builtin_order (order));
    return *out;
  }

  bool
  compare_exchange_weak (T &expected, T desired, memory_order success,
                         memory_order failure) noexcept
  {
    return __atomic_compare_exchange (&m_value, &expected, &desired, true,
                                      detail::to_builtin_order (success),
                                      detail::to_builtin_order (failure));
  }

  bool
  compare_exchange_weak (T &expected, T desired,
                         memory_order order = memory_order::seq_cst) noexcept
  {
    return compare_exchange_weak (expected, desired, order,
                                  detail::failure_order_for (order));
  }

  bool
  compare_exchange_strong (T &expected, T desired, memory_order success,
                           memory_order failure) noexcept
  {
    return __atomic_compare_exchange (&m_value, &expected, &desired, false,
                                      detail::to_builtin_order (success),
                                      detail::to_builtin_order (failure));
  }

  bool
  compare_exchange_strong (T &expected, T desired,
                           memory_order order = memory_order::seq_cst) noexcept
  {
    return compare_exchange_strong (expected, desired, order,
                                    detail::failure_order_for (order));
  }

  // Integral atomic operations.

  T
  fetch_add (T arg, memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_add (&m_value, arg,
                               detail::to_builtin_order (order));
  }

  T
  fetch_sub (T arg, memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_sub (&m_value, arg,
                               detail::to_builtin_order (order));
  }

  T
  fetch_and (T arg, memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_and (&m_value, arg,
                               detail::to_builtin_order (order));
  }

  T
  fetch_or (T arg, memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_or (&m_value, arg, detail::to_builtin_order (order));
  }

  T
  fetch_xor (T arg, memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_xor (&m_value, arg,
                               detail::to_builtin_order (order));
  }

  T
  operator++ () noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_add_fetch (&m_value, T{1},
                               detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator++ (int) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return fetch_add (T{1});
  }

  T
  operator-- () noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_sub_fetch (&m_value, T{1},
                               detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator-- (int) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return fetch_sub (T{1});
  }

  T
  operator+= (T arg) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_add_fetch (&m_value, arg,
                               detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator-= (T arg) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_sub_fetch (&m_value, arg,
                               detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator&= (T arg) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_and_fetch (&m_value, arg,
                               detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator|= (T arg) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_or_fetch (&m_value, arg,
                              detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator^= (T arg) noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_xor_fetch (&m_value, arg,
                               detail::to_builtin_order (memory_order::seq_cst));
  }

  // Object pointer atomic operations.

  T
  fetch_add (detail::ptrdiff_t arg,
             memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    using elem_t = remove_pointer_t<T>;
    return __atomic_fetch_add (
        &m_value, arg * static_cast<detail::ptrdiff_t> (sizeof (elem_t)),
        detail::to_builtin_order (order));
  }

  T
  fetch_sub (detail::ptrdiff_t arg,
             memory_order order = memory_order::seq_cst) noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    using elem_t = remove_pointer_t<T>;
    return __atomic_fetch_sub (
        &m_value, arg * static_cast<detail::ptrdiff_t> (sizeof (elem_t)),
        detail::to_builtin_order (order));
  }

  T
  operator++ () noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_add (1) + 1;
  }

  T
  operator++ (int) noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_add (1);
  }

  T
  operator-- () noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_sub (1) - 1;
  }

  T
  operator-- (int) noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_sub (1);
  }

  T
  operator+= (detail::ptrdiff_t arg) noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_add (arg) + arg;
  }

  T
  operator-= (detail::ptrdiff_t arg) noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_sub (arg) - arg;
  }

private:
  alignas (detail::atomic_alignment_v<T>) T m_value{};
};

template <typename T>
class atomic_ref
{
  static_assert (is_trivially_copyable_v<T>,
                 "ktl::atomic_ref<T> requires a trivially copyable type");
  static_assert (__atomic_always_lock_free (sizeof (T), nullptr),
                 "ktl::atomic_ref<T> must be always lock-free in the kernel");

public:
  using value_type = T;
  static constexpr size_t required_alignment = detail::atomic_alignment_v<T>;
  static constexpr bool is_always_lock_free
      = __atomic_always_lock_free (sizeof (T), nullptr);

  explicit atomic_ref (T &obj) noexcept : m_ptr (&obj) {}
  atomic_ref (const atomic_ref &) noexcept = default;
  atomic_ref &operator= (const atomic_ref &) = delete;

  [[nodiscard]] bool
  is_lock_free () const noexcept
  {
    return __atomic_is_lock_free (sizeof (T), m_ptr);
  }

  void
  store (T desired, memory_order order = memory_order::seq_cst) const noexcept
  {
    __atomic_store (m_ptr, &desired, detail::to_builtin_order (order));
  }

  T
  operator= (T desired) const noexcept
  {
    store (desired);
    return desired;
  }

  [[nodiscard]] T
  load (memory_order order = memory_order::seq_cst) const noexcept
  {
    alignas (T) unsigned char buf[sizeof (T)];
    T *out = reinterpret_cast<T *> (buf);
    __atomic_load (m_ptr, out, detail::to_builtin_order (order));
    return *out;
  }

  operator T () const noexcept { return load (); }

  T
  exchange (T desired,
            memory_order order = memory_order::seq_cst) const noexcept
  {
    alignas (T) unsigned char buf[sizeof (T)];
    T *out = reinterpret_cast<T *> (buf);
    __atomic_exchange (m_ptr, &desired, out, detail::to_builtin_order (order));
    return *out;
  }

  bool
  compare_exchange_weak (T &expected, T desired, memory_order success,
                         memory_order failure) const noexcept
  {
    return __atomic_compare_exchange (m_ptr, &expected, &desired, true,
                                      detail::to_builtin_order (success),
                                      detail::to_builtin_order (failure));
  }

  bool
  compare_exchange_weak (
      T &expected, T desired,
      memory_order order = memory_order::seq_cst) const noexcept
  {
    return compare_exchange_weak (expected, desired, order,
                                  detail::failure_order_for (order));
  }

  bool
  compare_exchange_strong (T &expected, T desired, memory_order success,
                           memory_order failure) const noexcept
  {
    return __atomic_compare_exchange (m_ptr, &expected, &desired, false,
                                      detail::to_builtin_order (success),
                                      detail::to_builtin_order (failure));
  }

  bool
  compare_exchange_strong (
      T &expected, T desired,
      memory_order order = memory_order::seq_cst) const noexcept
  {
    return compare_exchange_strong (expected, desired, order,
                                    detail::failure_order_for (order));
  }

  // Integral atomic_ref operations.

  T
  fetch_add (T arg, memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_add (m_ptr, arg, detail::to_builtin_order (order));
  }

  T
  fetch_sub (T arg, memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_sub (m_ptr, arg, detail::to_builtin_order (order));
  }

  T
  fetch_and (T arg, memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_and (m_ptr, arg, detail::to_builtin_order (order));
  }

  T
  fetch_or (T arg, memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_or (m_ptr, arg, detail::to_builtin_order (order));
  }

  T
  fetch_xor (T arg, memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_fetch_xor (m_ptr, arg, detail::to_builtin_order (order));
  }

  T
  operator++ () const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_add_fetch (
        m_ptr, T{1}, detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator++ (int) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return fetch_add (T{1});
  }

  T
  operator-- () const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_sub_fetch (
        m_ptr, T{1}, detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator-- (int) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return fetch_sub (T{1});
  }

  T
  operator+= (T arg) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_add_fetch (
        m_ptr, arg, detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator-= (T arg) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_sub_fetch (
        m_ptr, arg, detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator&= (T arg) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_and_fetch (
        m_ptr, arg, detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator|= (T arg) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_or_fetch (
        m_ptr, arg, detail::to_builtin_order (memory_order::seq_cst));
  }

  T
  operator^= (T arg) const noexcept
    requires (detail::is_atomic_integral_v<T>)
  {
    return __atomic_xor_fetch (
        m_ptr, arg, detail::to_builtin_order (memory_order::seq_cst));
  }

  // Object pointer atomic_ref operations.

  T
  fetch_add (detail::ptrdiff_t arg,
             memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    using elem_t = remove_pointer_t<T>;
    return __atomic_fetch_add (
        m_ptr, arg * static_cast<detail::ptrdiff_t> (sizeof (elem_t)),
        detail::to_builtin_order (order));
  }

  T
  fetch_sub (detail::ptrdiff_t arg,
             memory_order order = memory_order::seq_cst) const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    using elem_t = remove_pointer_t<T>;
    return __atomic_fetch_sub (
        m_ptr, arg * static_cast<detail::ptrdiff_t> (sizeof (elem_t)),
        detail::to_builtin_order (order));
  }

  T
  operator++ () const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_add (1) + 1;
  }

  T
  operator++ (int) const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_add (1);
  }

  T
  operator-- () const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_sub (1) - 1;
  }

  T
  operator-- (int) const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_sub (1);
  }

  T
  operator+= (detail::ptrdiff_t arg) const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_add (arg) + arg;
  }

  T
  operator-= (detail::ptrdiff_t arg) const noexcept
    requires (detail::is_atomic_object_pointer_v<T>)
  {
    return fetch_sub (arg) - arg;
  }

private:
  T *m_ptr;
};

} // namespace ktl

#endif // KTL_ATOMIC_H
