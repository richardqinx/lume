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
// Copyright 2023 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_BACKTRACE_H
#define LIB_ARCH_BACKTRACE_H

#include <ktl/utility.h>
#include <lib/arch/internal/arch-backtrace.h>
#include <ktl/compare.h>

#include <ktl/concepts.h>
#include <stdint.h>
#include <ktl/iterator.h>
#include <ktl/ranges.h>
#include <ktl/span.h>
#include <ktl/type_traits.h>

namespace arch
{

// The frame_pointer_backtrace and shadow_call_stack_backtrace classes (see below)
// provide container-like APIs for safely traversing a backtrace from either
// source using forward iteration.
//
// This stores a backtrace from either of those in a fixed-sized buffer, and
// returns the number of frames stored there.  The optional third argument can
// be `__builtin_return_address(0)` in the function where the backtrace was
// collected.  This will be included as the innermost frame if the backtrace
// doesn't already record it there, such as when the collecting function has
// no frame pointer itself.
template <class backtrace>
inline size_t
store_backtrace (backtrace &&bt_arg, ktl::span<uintptr_t> pcs,
                 void *raptr = nullptr)
{
  auto &&bt = ktl::forward<backtrace> (bt_arg);
  if (pcs.empty ()) [[unlikely]]
    {
      return 0;
    }

  // Prepend the immediate return address if it's not the innermost caller
  // already, in case the capturing function doesn't have a frame pointer or
  // shadow-call-stack spill itself.  (The latter should technically be
  // impossible, since the arch::get_shadow_call_stack_pointer() call always
  // requires a spill of the return-address register.)
  uintptr_t ra = reinterpret_cast<uintptr_t> (raptr);
  if (raptr && bt.empty ())
    {
      pcs.front () = ra;
      return 1;
    }

  size_t i = 0;
  for (uintptr_t pc : bt)
    {
      if (raptr && i == 0 && pc != ra)
        {
          pcs[i++] = ra;
        }
      if (i == pcs.size ())
        {
          break;
        }
      pcs[i++] = pc;
    }
  return i;
}

// Each frame records its caller's FP and PC (return address).  A call pushes
// the PC and the prologue then pushes the caller's FP (x86), or the prologue
// pushes the return-address register and PC together (other CPUs). Since the
// stack grows down, the PC is always just after the FP in memory.  It then
// sets the FP to point at (or above) the FP, PC pair just pushed.  On x86 it's
// unavoidable that the FP is two words below the CFA (SP at call site), since
// the call itself puts the PC there; the FP points directly to the FP, PC pair
// describing the caller.  On ARM, the compiler will often place the FP, PC
// pair at the bottom of the new frame instead of the top; the FP points
// directly to the FP, PC pair describing the caller, but there's no guarantee
// where the FP is in relation to the CFA.  On RISC-V, the FP is set to the CFA
// (SP at call site / entry); so it points *just past* the FP, PC pair
// describing the caller, but it's also guaranteed to be the CFA.
struct call_frame
{
  // Frames are ordered by FP address.  Since stacks grow down, the least
  // address means the innermost callee.
  constexpr auto operator<=> (const call_frame &) const = default;

  // On most machines, this is the CFA, which is the SP at the call site and
  // thus the address that's the upper bound on this call frame.  On ARM it's
  // more likely to be near the bottom of the frame, but will still at least be
  // an upper bound on the address range of the next frame in.
  uintptr_t
  frame_address () const
  {
    return fp ? reinterpret_cast<uintptr_t> (
                    fp + arch::internal::ARCH_FP_OFFSET + 1)
              : 0;
  }

  const call_frame *fp = nullptr;
  uintptr_t pc = 0;
};

// The template parameter to frame_pointer_backtrace is the type of a callable
// object to determine whether it's safe to dereference a known-aligned pointer
// that's expected to be on the stack.  The type must be default-constructible
// and copyable.  But a non-default object can be passed to back_trace().
template <typename T>
concept IsOnStackApi = ktl::default_initializable<T> && ktl::copyable<T>
                       && requires (T is_on_stack, const call_frame *fp) {
                            { is_on_stack (fp) } -> ktl::convertible_to<bool>;
                          };

// A frame_pointer_backtrace is a forward iterator object that also acts as its
// own forward-range object.  So in a range-based for loop it yields a list of
// uintptr_t PC values.  When the optional second template parameter is true,
// it instead yields a list of call_frame values.
template <IsOnStackApi IsOnStack, bool WithFp = false>
class frame_pointer_backtrace
{
public:
  using iterator = frame_pointer_backtrace;
  using const_iterator = iterator;
  using value_type = ktl::conditional_t<WithFp, call_frame, uintptr_t>;
  using difference_type = ptrdiff_t;
  using reference = const value_type &;
  using pointer = const value_type *;
  using iterator_category = ktl::forward_iterator_tag;

  frame_pointer_backtrace () = default;
  frame_pointer_backtrace (const frame_pointer_backtrace &) = default;
  frame_pointer_backtrace &operator= (const frame_pointer_backtrace &)
      = default;

  // The caller evaluates the default argument to supply its own backtrace:
  // `for (uintptr_t pc : frame_pointer_backtrace::back_trace()) { ... }` or
  // `vector<uintptr_t>(frame_pointer_backtrace::back_trace(),
  // frame_pointer_backtrace::end())`.  That way the immediate caller itself is
  // not included in the backtrace.
  static frame_pointer_backtrace
  back_trace (const call_frame *fp
              = static_cast<const call_frame *> (__builtin_frame_address (0)),
              IsOnStack is_on_stack = {})
  {
    frame_pointer_backtrace bt;
    bt.m_is_on_stack = is_on_stack;
    // m_frame is a copy of the call_frame describing the caller's caller.  If
    // this object instead held only a call_frame* pointer, that would be a
    // pointer into the caller's frame and so would not be valid after the
    // caller returns.  But since the backtrace intentionally omits the
    // immediate caller, it's reasonable to expect that some callers might be
    // returning the backtrace object.  The increment operator just does a
    // copy with arch adjustment and safety checks (alignment and on-stack).
    // If the safety checks fail, the object winds up in empty / end() state.
    bt.m_frame.fp = fp;
    ++bt;
    return bt;
  }

  static frame_pointer_backtrace
  back_trace (uintptr_t pc)
  {
    return back_trace (reinterpret_cast<const call_frame *> (pc));
  }

  // Container interface.

  bool
  empty () const
  {
    return *this == end ();
  }

  iterator
  begin () const
  {
    return *this;
  }

  static iterator
  end ()
  {
    return {};
  }

  // Iterator interface.

  bool
  operator== (const frame_pointer_backtrace &other) const
  {
    return m_frame == other.m_frame;
  }

  frame_pointer_backtrace &
  operator++ ()
  { // prefix
    static_assert (ktl::ranges::forward_range<frame_pointer_backtrace>);
    if (m_frame.fp && is_aligned (m_frame.fp))
      {
        const call_frame *fp = m_frame.fp + arch::internal::ARCH_FP_OFFSET;
        if (m_is_on_stack (fp)) [[likely]]
          {
            m_frame = *fp;
            return *this;
          }
      }
    m_frame = {};
    return *this;
  }

  frame_pointer_backtrace
  operator++ (int)
  { // postfix
    auto old = *this;
    ++*this;
    return old;
  }

  value_type
  operator* () const
  {
    if constexpr (WithFp)
      {
        return m_frame;
      }
    else
      {
        return m_frame.pc;
      }
  }

private:
  static bool
  is_aligned (const call_frame *fp)
  {
    return reinterpret_cast<uintptr_t> (fp) % alignof (call_frame) == 0;
  }

  call_frame m_frame;
  [[no_unique_address]] IsOnStack m_is_on_stack{};
};

// Note there is no back_trace() method here as in frame_pointer_backtrace.
// arch::get_shadow_call_stack_pointer() can be used to get the upper bound of the
// currently-used shadow-call-stack, but finding the lower bound depends on the
// runtime environment's exact details.  So both fetching the base address and
// checking whether the current shadow-call-stack pointer falls within the
// allocated bounds must be dealt with before passing the constructor a valid
// span of the in-use part of the shadow-call-stack.
class shadow_call_stack_backtrace
{
public:
  shadow_call_stack_backtrace () = default;

  shadow_call_stack_backtrace (const shadow_call_stack_backtrace &) = default;

  explicit shadow_call_stack_backtrace (ktl::span<const uintptr_t> stack)
      : m_stack (stack)
  {
  }

  shadow_call_stack_backtrace (ktl::span<const uintptr_t> stack, uintptr_t sp)
      : m_stack (stack)
  {
    shrink_to_sp (sp);
  }

  shadow_call_stack_backtrace &operator= (const shadow_call_stack_backtrace &)
      = default;

  // The shadow call stack grows up, so iterating over frames from innermost to
  // outermost has to go last to first.

  bool
  empty () const
  {
    return m_stack.empty ();
  }

  auto
  begin () const
  {
    return m_stack.rbegin ();
  }

  auto
  end () const
  {
    return m_stack.rend ();
  }

  bool
  is_valid_sp (uintptr_t sp) const
  {
    return is_valid_sp (sp, reinterpret_cast<uintptr_t> (m_stack.data ()),
                        m_stack.size_bytes ());
  }

  static bool
  is_valid_sp (uintptr_t sp, uintptr_t base, size_t size)
  {
    return sp >= base && sp - base <= size && sp % sizeof (uintptr_t) == 0;
  }

  void
  shrink_to_sp (uintptr_t sp)
  {
    if (is_valid_sp (sp))
      {
        m_stack = m_stack.subspan (0, reinterpret_cast<const uintptr_t *> (sp)
                                          - m_stack.data ());
      }
    else
      {
        m_stack = {};
      }
    // An outermost return address of zero can be used as a marker not to look
    // further back.
    while (!m_stack.empty () && m_stack.front () == 0)
      {
        m_stack = m_stack.subspan (1);
      }
  }

private:
  ktl::span<const uintptr_t> m_stack;
};
static_assert (ktl::ranges::random_access_range<shadow_call_stack_backtrace>);

#if defined(__riscv) && defined(CONFIG_SHADOW_CALL_STACK)
// This has to be defined separately in assembly (not inline asm), even though
// it just fetches a register.
extern "C" uintptr_t get_shadow_call_stack_pointer ();
#else
constexpr uintptr_t
get_shadow_call_stack_pointer ()
{
  return 0;
}
#endif

} // namespace arch

#endif // LIB_ARCH_BACKTRACE_H
