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
 * Adapted from Fuchsia's lib/fit/function.h (BSD-style license).
 */
// Allocation-free, move-only inline callable wrappers for the Lume kernel.

#ifndef KBL_INLINE_FUNCTION_H
#define KBL_INLINE_FUNCTION_H

#include <kbl/align.h>
#include <ktl/functional.h>
#include <ktl/new.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace kbl
{

// Default inline storage capacity (in bytes) for inline_function and
// inline_callback.  Two pointers fit typical captures such as a `this` pointer
// plus a member pointer or context pointer.
inline constexpr size_t DEFAULT_INLINE_TARGET_SIZE = sizeof (void *) * 2;

namespace internal
{

constexpr size_t
round_up_to_word (size_t value) noexcept
{
  return value == 0 ? sizeof (void *) : round_up (value, sizeof (void *));
}

struct base_target_ops
{
  void (*move) (void *from, void *to) noexcept;
  void (*destroy) (void *bits) noexcept;
};

template <typename Result, typename... Args>
struct target_ops final : public base_target_ops
{
  Result (*invoke) (void *bits, Args... args);
};

inline void
trivial_target_destroy (void * /*bits*/) noexcept
{
}

inline void
null_target_move (void * /*from*/, void * /*to*/) noexcept
{
}

template <size_t Size>
inline void
trivial_target_move (void *from, void *to) noexcept
{
  memcpy (to, from, Size);
}

inline void
null_target_invoke (void * /*bits*/)
{
  LX_PANIC ("kbl::inline_function invoked while empty");
}

inline constexpr target_ops<void> NULL_TARGET_OPS = {
  { &null_target_move, &trivial_target_destroy },
  &null_target_invoke,
};

template <typename Callable, typename Result, typename... Args>
struct inline_target
{
  static void
  move (void *from, void *to) noexcept
  {
    auto *src = static_cast<Callable *> (from);
    ::new (to) Callable (ktl::move (*src));
    src->~Callable ();
  }

  static void
  destroy (void *bits) noexcept
  {
    static_cast<Callable *> (bits)->~Callable ();
  }

  static Result
  invoke (void *bits, Args... args)
  {
    return ktl::invoke_r<Result> (*static_cast<Callable *> (bits),
                                  ktl::forward<Args> (args)...);
  }

  static constexpr target_ops<Result, Args...> OPS = {
    { ktl::is_trivially_move_constructible_v<Callable>
              && ktl::is_trivially_destructible_v<Callable>
          ? &trivial_target_move<sizeof (Callable)>
          : &move,
      ktl::is_trivially_destructible_v<Callable> ? &trivial_target_destroy
                                                 : &destroy },
    &invoke,
  };
};

template <typename T>
constexpr bool
is_null_callable (const T &target) noexcept
{
  if constexpr (ktl::is_pointer_v<T> || ktl::is_member_pointer_v<T>)
    {
      return target == nullptr;
    }
  else
    {
      return false;
    }
}

} // namespace internal

// Move-only polymorphic callable wrapper that stores its target strictly
// inline without heap allocation.  Attempting to store a callable larger than
// `InlineTargetSize` (rounded up to a word multiple) fails to compile.
//
// Example:
//   kbl::inline_function<int (int)> add = [x] (int y) { return x + y; };
//   int z = add (3);
template <typename Signature,
          size_t InlineTargetSize = DEFAULT_INLINE_TARGET_SIZE>
class inline_function;

template <typename Result, typename... Args, size_t InlineTargetSize>
class inline_function<Result (Args...), InlineTargetSize>
{
  static constexpr size_t STORAGE_SIZE
      = internal::round_up_to_word (InlineTargetSize);

  template <typename T>
  static constexpr bool IS_SELF
      = ktl::is_same_v<ktl::remove_cvref_t<T>, inline_function>;

public:
  using result_type = Result;

  constexpr inline_function () noexcept : m_ops (&internal::NULL_TARGET_OPS) {}

  constexpr inline_function (decltype (nullptr)) noexcept : inline_function ()
  {
  }

  inline_function (const inline_function &) = delete;
  inline_function &operator= (const inline_function &) = delete;

  inline_function (inline_function &&other) noexcept
      : m_ops (ktl::exchange (other.m_ops, &internal::NULL_TARGET_OPS))
  {
    m_ops->move (other.m_storage, m_storage);
  }

  template <
      typename Callable, typename Decayed = ktl::decay_t<Callable>,
      typename = ktl::enable_if_t<
          !IS_SELF<Callable> && !ktl::is_same_v<Decayed, decltype (nullptr)>
          && ktl::is_invocable_r_v<Result, Decayed &, Args...>>>
  inline_function (Callable &&target)
  {
    initialize_target (ktl::forward<Callable> (target));
  }

  ~inline_function () noexcept { m_ops->destroy (m_storage); }

  inline_function &
  operator= (decltype (nullptr)) noexcept
  {
    reset ();
    return *this;
  }

  inline_function &
  operator= (inline_function &&other) noexcept
  {
    if (this != &other)
      {
        m_ops->destroy (m_storage);
        m_ops = ktl::exchange (other.m_ops, &internal::NULL_TARGET_OPS);
        m_ops->move (other.m_storage, m_storage);
      }
    return *this;
  }

  template <
      typename Callable, typename Decayed = ktl::decay_t<Callable>,
      typename = ktl::enable_if_t<
          !IS_SELF<Callable> && !ktl::is_same_v<Decayed, decltype (nullptr)>
          && ktl::is_invocable_r_v<Result, Decayed &, Args...>>>
  inline_function &
  operator= (Callable &&target)
  {
    m_ops->destroy (m_storage);
    initialize_target (ktl::forward<Callable> (target));
    return *this;
  }

  [[nodiscard]] explicit
  operator bool () const noexcept
  {
    return m_ops != &internal::NULL_TARGET_OPS;
  }

  [[nodiscard]] friend bool
  operator== (const inline_function &fn, decltype (nullptr)) noexcept
  {
    return !static_cast<bool> (fn);
  }

  [[nodiscard]] friend bool
  operator== (decltype (nullptr), const inline_function &fn) noexcept
  {
    return !static_cast<bool> (fn);
  }

  void
  reset () noexcept
  {
    m_ops->destroy (m_storage);
    m_ops = &internal::NULL_TARGET_OPS;
  }

  void
  swap (inline_function &other) noexcept
  {
    if (this == &other)
      {
        return;
      }
    inline_function tmp (ktl::move (other));
    other = ktl::move (*this);
    *this = ktl::move (tmp);
  }

  Result
  operator() (Args... args) const
  {
    LX_ASSERT (static_cast<bool> (*this));
    const auto *typed_ops
        = static_cast<const internal::target_ops<Result, Args...> *> (m_ops);
    return typed_ops->invoke (m_storage, ktl::forward<Args> (args)...);
  }

private:
  template <typename Callable>
  void
  initialize_target (Callable &&target)
  {
    using decayed_type = ktl::decay_t<Callable>;
    static_assert (
        sizeof (decayed_type) <= STORAGE_SIZE,
        "Callable exceeds kbl::inline_function inline storage size");
    static_assert (
        alignof (decayed_type) <= alignof (void *),
        "Callable alignment exceeds kbl::inline_function alignment");
    static_assert (ktl::is_nothrow_move_constructible_v<decayed_type>,
                   "Callable must be nothrow move constructible");

    if (internal::is_null_callable (target))
      {
        m_ops = &internal::NULL_TARGET_OPS;
        return;
      }
    ::new (m_storage) decayed_type (ktl::forward<Callable> (target));
    m_ops = &internal::inline_target<decayed_type, Result, Args...>::OPS;
  }

  const internal::base_target_ops *m_ops;
  alignas (void *) mutable uint8_t m_storage[STORAGE_SIZE];
};

// Run-once move-only inline callable wrapper.  The stored target is moved out
// and destroyed on the first invocation, leaving the callback empty.
template <typename Signature,
          size_t InlineTargetSize = DEFAULT_INLINE_TARGET_SIZE>
class inline_callback;

template <typename Result, typename... Args, size_t InlineTargetSize>
class inline_callback<Result (Args...), InlineTargetSize>
{
public:
  using result_type = Result;

  constexpr inline_callback () noexcept = default;
  constexpr inline_callback (decltype (nullptr)) noexcept {}
  inline_callback (const inline_callback &) = delete;
  inline_callback &operator= (const inline_callback &) = delete;
  inline_callback (inline_callback &&) noexcept = default;
  inline_callback &operator= (inline_callback &&) noexcept = default;

  template <typename Callable,
            typename = ktl::enable_if_t<
                !ktl::is_same_v<ktl::remove_cvref_t<Callable>, inline_callback>
                && ktl::is_constructible_v<
                    inline_function<Result (Args...), InlineTargetSize>,
                    Callable &&>>>
  inline_callback (Callable &&target) : m_fn (ktl::forward<Callable> (target))
  {
  }

  inline_callback &
  operator= (decltype (nullptr)) noexcept
  {
    m_fn.reset ();
    return *this;
  }

  [[nodiscard]] explicit
  operator bool () const noexcept
  {
    return static_cast<bool> (m_fn);
  }

  [[nodiscard]] friend bool
  operator== (const inline_callback &cb, decltype (nullptr)) noexcept
  {
    return !static_cast<bool> (cb);
  }

  [[nodiscard]] friend bool
  operator== (decltype (nullptr), const inline_callback &cb) noexcept
  {
    return !static_cast<bool> (cb);
  }

  void
  reset () noexcept
  {
    m_fn.reset ();
  }

  Result
  operator() (Args... args)
  {
    auto fn = ktl::move (m_fn);
    return fn (ktl::forward<Args> (args)...);
  }

private:
  inline_function<Result (Args...), InlineTargetSize> m_fn;
};

} // namespace kbl

#endif // KBL_INLINE_FUNCTION_H
