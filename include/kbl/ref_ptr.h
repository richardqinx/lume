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
// Intrusive reference-counted smart pointer (kbl::ref_ptr<T>).
// Adapted from Zircon's fbl/ref_ptr.h.

#ifndef KBL_REF_PTR_H
#define KBL_REF_PTR_H

#include <kbl/recycler.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <lume/assert.h>

namespace kbl
{

template <typename T> class ref_ptr;

template <typename T> [[nodiscard]] ref_ptr<T> adopt_ref (T *ptr);

template <typename T> [[nodiscard]] ref_ptr<T> import_from_raw_ptr (T *ptr);

namespace detail
{

template <typename T> [[nodiscard]] ref_ptr<T> make_ref_ptr_no_adopt (T *ptr);

template <typename T> [[nodiscard]] T *leak_to_raw_ptr (ref_ptr<T> *ptr);

} // namespace detail

// Holds a strong reference to an intrusively reference-counted object of type
// T (typically deriving from kbl::ref_counted<T>).  When the reference count
// reaches 0, invokes T::kbl_recycle() if T derives from kbl::recyclable<T>,
// otherwise deletes the object.
template <typename T> class ref_ptr final
{
public:
  using element_type = T;

  constexpr ref_ptr () noexcept : m_ptr (nullptr) {}
  constexpr ref_ptr (decltype (nullptr)) noexcept : m_ptr (nullptr) {}

  // Constructs a ref_ptr from an already-adopted raw pointer.  Use adopt_ref()
  // for freshly constructed objects.
  explicit ref_ptr (T *p) noexcept : m_ptr (p)
  {
    if (m_ptr != nullptr)
      {
        m_ptr->add_ref ();
      }
  }

  ref_ptr (const ref_ptr &r) noexcept : ref_ptr (r.m_ptr) {}

  // Implicit upcast via copy construction.
  template <typename U>
    requires ktl::is_convertible_v<U *, T *>
  ref_ptr (const ref_ptr<U> &r) noexcept : ref_ptr (r.m_ptr)
  {
    static_assert ((ktl::is_class_v<T> == ktl::is_class_v<U>)
                       && (!ktl::is_class_v<T>
                           || ktl::has_virtual_destructor_v<T>
                           || ktl::is_same_v<T, const U>),
                   "Cannot convert ref_ptr<U> to ref_ptr<T> unless neither T "
                   "nor U are class/struct types, or T has a virtual "
                   "destructor, or T == const U");
  }

  ref_ptr &
  operator= (const ref_ptr &r)
  {
    // AddRef first so self-assignment is safe.
    if (r.m_ptr != nullptr)
      {
        r.m_ptr->add_ref ();
      }
    T *old = m_ptr;
    m_ptr = r.m_ptr;
    if (old != nullptr && old->release ())
      {
        recycle (old);
      }
    return *this;
  }

  ref_ptr (ref_ptr &&r) noexcept : m_ptr (r.m_ptr) { r.m_ptr = nullptr; }

  // Implicit upcast via move construction.
  // Take the raw pointer and clear r without changing the reference count.
  template <typename U>
    requires ktl::is_convertible_v<U *, T *>
  // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
  ref_ptr (ref_ptr<U> &&r) noexcept : m_ptr (r.m_ptr)
  {
    static_assert ((ktl::is_class_v<T> == ktl::is_class_v<U>)
                       && (!ktl::is_class_v<T>
                           || ktl::has_virtual_destructor_v<T>
                           || ktl::is_same_v<T, const U>),
                   "Cannot convert ref_ptr<U> to ref_ptr<T> unless neither T "
                   "nor U are class/struct types, or T has a virtual "
                   "destructor, or T == const U");
    r.m_ptr = nullptr;
  }

  ref_ptr &
  operator= (ref_ptr &&r)
  {
    ref_ptr (ktl::move (r)).swap (*this);
    return *this;
  }

  // Construct via explicit downcast; ptr must refer to the same object as
  // base.
  // Clear base after taking ownership; the reference count stays unchanged.
  template <typename BaseType>
  // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
  ref_ptr (T *ptr, ref_ptr<BaseType> &&base) noexcept : m_ptr (ptr)
  {
    LX_ASSERT (static_cast<BaseType *> (m_ptr) == base.m_ptr);
    base.m_ptr = nullptr;
  }

  template <typename BaseRefPtr>
  [[nodiscard]] static ref_ptr
  downcast (BaseRefPtr base)
  {
    static_assert (
        ktl::is_same_v<BaseRefPtr, ref_ptr<typename BaseRefPtr::element_type>>,
        "BaseRefPtr must be a kbl::ref_ptr<T>");

    if (base != nullptr)
      {
        return import_from_raw_ptr<T> (
            static_cast<T *> (detail::leak_to_raw_ptr (&base)));
      }
    return nullptr;
  }

  ~ref_ptr ()
  {
    T *ptr = m_ptr;
    // Clear m_ptr first to help detect re-entrancy in ~T.
    m_ptr = nullptr;
    if (ptr != nullptr && ptr->release ())
      {
        recycle (ptr);
      }
  }

  void
  reset (T *ptr = nullptr)
  {
    ref_ptr (ptr).swap (*this);
  }

  void
  swap (ref_ptr &r) noexcept
  {
    T *p = m_ptr;
    m_ptr = r.m_ptr;
    r.m_ptr = p;
  }

  [[nodiscard]] T *
  get () const noexcept
  {
    return m_ptr;
  }

  [[nodiscard]] T &
  operator* () const noexcept
  {
    return *m_ptr;
  }

  [[nodiscard]] T *
  operator->() const noexcept
  {
    return m_ptr;
  }

  [[nodiscard]] explicit
  operator bool () const noexcept
  {
    return m_ptr != nullptr;
  }

  [[nodiscard]] bool
  operator== (decltype (nullptr)) const noexcept
  {
    return m_ptr == nullptr;
  }

  [[nodiscard]] bool
  operator== (const ref_ptr<T> &other) const noexcept
  {
    return m_ptr == other.m_ptr;
  }

private:
  template <typename U> friend class ref_ptr;
  friend ref_ptr<T> adopt_ref<T> (T *);
  friend ref_ptr<T> import_from_raw_ptr<> (T *);
  friend ref_ptr<T> detail::make_ref_ptr_no_adopt<> (T *ptr);
  friend T *detail::leak_to_raw_ptr<> (ref_ptr<T> *);

  enum class adopt_tag
  {
    ADOPT,
  };
  enum class no_adopt_tag
  {
    NO_ADOPT,
  };

  ref_ptr (T *ptr, adopt_tag) noexcept : m_ptr (ptr)
  {
    if (m_ptr != nullptr)
      {
        m_ptr->adopt ();
      }
  }

  ref_ptr (T *ptr, no_adopt_tag) noexcept : m_ptr (ptr) {}

  static void
  recycle (T *ptr)
  {
    if constexpr (::kbl::detail::has_kbl_recycle_v<T>)
      {
        ::kbl::detail::recycler<T>::recycle (ptr);
      }
    else
      {
        delete ptr;
      }
  }

  T *m_ptr;
};

template <typename T>
inline void
swap (ref_ptr<T> &lhs, ref_ptr<T> &rhs) noexcept
{
  lhs.swap (rhs);
}

// Constructs a ref_ptr from a freshly created object that has not been adopted
// yet.
template <typename T>
[[nodiscard]] inline ref_ptr<T>
adopt_ref (T *ptr)
{
  return ref_ptr<T> (ptr, ref_ptr<T>::adopt_tag::ADOPT);
}

// Export a pointer from a ref_ptr to a raw pointer without modifying its
// reference count.  Caller is responsible for balancing via
// import_from_raw_ptr().
template <typename T>
[[nodiscard]] inline T *
export_to_raw_ptr (ref_ptr<T> *ptr)
{
  return detail::leak_to_raw_ptr (ptr);
}

// Import a raw pointer previously exported via export_to_raw_ptr() without
// modifying its reference count.
template <typename T>
[[nodiscard]] inline ref_ptr<T>
import_from_raw_ptr (T *ptr)
{
  return detail::make_ref_ptr_no_adopt (ptr);
}

namespace detail
{

template <typename T>
[[nodiscard]] inline ref_ptr<T>
make_ref_ptr_no_adopt (T *ptr)
{
  return ref_ptr<T> (ptr, ref_ptr<T>::no_adopt_tag::NO_ADOPT);
}

template <typename T>
[[nodiscard]] inline T *
leak_to_raw_ptr (ref_ptr<T> *ptr)
{
  T *ret = ptr->m_ptr;
  ptr->m_ptr = nullptr;
  return ret;
}

// Wrapper class that can be friended by T when T's constructor is private.
template <typename T> class make_ref_counted_helper final
{
public:
  template <typename... Args>
  [[nodiscard]] static ref_ptr<T>
  make_ref_counted (Args &&...args)
  {
    return adopt_ref<T> (new T (ktl::forward<Args> (args)...));
  }
};

} // namespace detail

template <typename T, typename... Args>
[[nodiscard]] inline ref_ptr<T>
make_ref_counted (Args &&...args)
{
  return detail::make_ref_counted_helper<T>::make_ref_counted (
      ktl::forward<Args> (args)...);
}

} // namespace kbl

#endif // KBL_REF_PTR_H
