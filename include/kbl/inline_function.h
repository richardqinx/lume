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
//
// Signature specifies the call expression, e.g. void (int) or int (int).
// Move-only targets, including lambdas capturing owned resources, are allowed;
// copying the wrapper is not.  Move construction/assignment transfers the
// target and leaves the source empty.  Assigning nullptr or reset releases it.
//
// The capacity is rounded up to sizeof (void *); a zero request still reserves
// one word.  Targets must fit that capacity, have at most pointer alignment,
// and be nothrow move-constructible.  Oversized/over-aligned targets fail at
// compile time instead of falling back to heap allocation.
//
// A null function/member pointer or nullptr creates an empty wrapper.  Check
// operator bool or compare with nullptr before an optional call: invoking an
// empty wrapper asserts.  operator() is const on the wrapper but may invoke a
// mutable target.  It does not imply thread-safe access to that target.
//
// This is the inline-only part of the upstream function facility.  It has no
// allocating fallback, shared-target share (), or target-introspection API.
// Unlike upstream's explicitly deleted callback-to-function conversions, the
// generic callable constructor accepts any compatible target that fits; a
// run-once target remains run-once even when stored in an inline_function.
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

  // Construct an empty wrapper; invoking it is an error.
  constexpr inline_function () noexcept : m_ops (&internal::NULL_TARGET_OPS) {}

  constexpr inline_function (decltype (nullptr)) noexcept : inline_function ()
  {
  }

  inline_function (const inline_function &) = delete;
  inline_function &operator= (const inline_function &) = delete;

  // Transfer the target and leave other empty without allocating.
  inline_function (inline_function &&other) noexcept
      : m_ops (ktl::exchange (other.m_ops, &internal::NULL_TARGET_OPS))
  {
    m_ops->move (other.m_storage, m_storage);
  }

  // Bind a callable with a compatible signature.  Null function/member
  // pointers select the empty state; functors must provide the required call.
  template <
      typename Callable, typename Decayed = ktl::decay_t<Callable>,
      typename = ktl::enable_if_t<
          !IS_SELF<Callable> && !ktl::is_same_v<Decayed, decltype (nullptr)>
          && ktl::is_invocable_r_v<Result, Decayed &, Args...>>>
  inline_function (Callable &&target)
  {
    initialize_target (ktl::forward<Callable> (target));
  }

  // Release the target and any resources owned by its captures.
  ~inline_function () noexcept { m_ops->destroy (m_storage); }

  // Clear the target.  Subsequent invocation requires binding a new one.
  inline_function &
  operator= (decltype (nullptr)) noexcept
  {
    reset ();
    return *this;
  }

  // Release this target and transfer other's, leaving other empty.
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

  // Replace the target with a compatible callable, using the same inline
  // capacity, alignment, and nothrow-move requirements as construction.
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

  // True only while a nonempty target is bound.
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

  // Destroy the target and restore the null state.
  void
  reset () noexcept
  {
    m_ops->destroy (m_storage);
    m_ops = &internal::NULL_TARGET_OPS;
  }

  // Exchange targets by move, without copying them or allocating storage.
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

  // Invoke the target with forwarded arguments; assert if it is empty.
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
//
// A callback can own a move-only target and release its captured resources
// after the invocation completes.  The wrapper is emptied before the target
// runs, so a re-entrant observer sees it as already consumed.  A consumed
// callback has the same null/bool state as one assigned nullptr; invoking it
// again asserts rather than silently skipping the call.
//
// Use inline_function when repeated invocation is intended.  Both facilities
// have the same fixed inline-storage restrictions and allocate nothing.
// There is no share () facility: moving transfers the sole callable wrapper.
// To coordinate service/timeout completion paths, callers must supply their
// own shared state and synchronization instead of copying this callback.
// Checking and invoking a callback across threads requires external locking;
// run-once semantics alone do not make concurrent calls safe.
//
// Example:
//   kbl::inline_callback<void (bool)> complete = handle_completion;
//   if (complete)
//     {
//       complete (true); // Subsequent checks observe an empty callback.
//     }
template <typename Signature,
          size_t InlineTargetSize = DEFAULT_INLINE_TARGET_SIZE>
class inline_callback;

template <typename Result, typename... Args, size_t InlineTargetSize>
class inline_callback<Result (Args...), InlineTargetSize>
{
public:
  using result_type = Result;

  // Default/null construction has no target; move transfers its pending call.
  constexpr inline_callback () noexcept = default;
  constexpr inline_callback (decltype (nullptr)) noexcept {}
  inline_callback (const inline_callback &) = delete;
  inline_callback &operator= (const inline_callback &) = delete;
  inline_callback (inline_callback &&) noexcept = default;
  inline_callback &operator= (inline_callback &&) noexcept = default;

  // Bind a compatible target that satisfies inline_function's storage rules.
  template <typename Callable,
            typename = ktl::enable_if_t<
                !ktl::is_same_v<ktl::remove_cvref_t<Callable>, inline_callback>
                && ktl::is_constructible_v<
                    inline_function<Result (Args...), InlineTargetSize>,
                    Callable &&>>>
  inline_callback (Callable &&target) : m_fn (ktl::forward<Callable> (target))
  {
  }

  // Discard an uncalled target and any captured resources.
  inline_callback &
  operator= (decltype (nullptr)) noexcept
  {
    m_fn.reset ();
    return *this;
  }

  // True only while the callback has an unconsumed target.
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

  // Cancel a pending invocation without calling the target.
  void
  reset () noexcept
  {
    m_fn.reset ();
  }

  // Empty the wrapper before invoking the moved target.  The local owns its
  // captures until this call returns, even if the target destroys the wrapper.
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
