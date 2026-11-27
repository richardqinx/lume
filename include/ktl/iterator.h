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
// Freestanding C++23 iterator operations for the Lume kernel.

#ifndef KTL_ITERATOR_H
#define KTL_ITERATOR_H

#include <ktl/array.h>
#include <ktl/initializer_list.h>
#include <ktl/type_traits.h>
#include <linux/types.h>

namespace ktl
{

namespace detail
{

template <typename Iterator>
class reverse_iterator
{
public:
  using iterator_type = Iterator;
  using reference = decltype (*declval<Iterator &> ());

  constexpr reverse_iterator () = default;
  constexpr explicit reverse_iterator (Iterator iterator) : current_ (iterator) {}

  [[nodiscard]] constexpr Iterator base () const { return current_; }

  [[nodiscard]] constexpr reference operator* () const
  {
    Iterator iterator = current_;
    return *--iterator;
  }

  [[nodiscard]] constexpr auto operator-> () const
  {
    Iterator iterator = current_;
    --iterator;
    return iterator;
  }

  constexpr reverse_iterator &operator++ ()
  {
    --current_;
    return *this;
  }

  constexpr reverse_iterator operator++ (int)
  {
    reverse_iterator copy = *this;
    --current_;
    return copy;
  }

  constexpr reverse_iterator &operator-- ()
  {
    ++current_;
    return *this;
  }

  constexpr reverse_iterator operator-- (int)
  {
    reverse_iterator copy = *this;
    ++current_;
    return copy;
  }

  friend constexpr bool operator== (const reverse_iterator &,
                                    const reverse_iterator &) = default;

private:
  Iterator current_{};
};

} // namespace detail

template <typename Container>
[[nodiscard]] constexpr auto begin (Container &container)
    -> decltype (container.begin ())
{
  return container.begin ();
}

template <typename Container>
[[nodiscard]] constexpr auto begin (const Container &container)
    -> decltype (container.begin ())
{
  return container.begin ();
}

template <typename T, size_t N>
[[nodiscard]] constexpr T *begin (T (&array)[N]) noexcept
{
  return array;
}

template <typename T>
[[nodiscard]] constexpr const T *begin (initializer_list<T> values) noexcept
{
  return values.begin ();
}

template <typename Container>
[[nodiscard]] constexpr auto cbegin (const Container &container)
    -> decltype (ktl::begin (container))
{
  return ktl::begin (container);
}

template <typename T, size_t N>
[[nodiscard]] constexpr const T *cbegin (const T (&array)[N]) noexcept
{
  return array;
}

template <typename T>
[[nodiscard]] constexpr const T *cbegin (initializer_list<T> values) noexcept
{
  return values.begin ();
}

template <typename Container>
[[nodiscard]] constexpr auto end (Container &container)
    -> decltype (container.end ())
{
  return container.end ();
}

template <typename Container>
[[nodiscard]] constexpr auto end (const Container &container)
    -> decltype (container.end ())
{
  return container.end ();
}

template <typename T, size_t N>
[[nodiscard]] constexpr T *end (T (&array)[N]) noexcept
{
  return array + N;
}

template <typename T>
[[nodiscard]] constexpr const T *end (initializer_list<T> values) noexcept
{
  return values.end ();
}

template <typename Container>
[[nodiscard]] constexpr auto cend (const Container &container)
    -> decltype (ktl::end (container))
{
  return ktl::end (container);
}

template <typename T, size_t N>
[[nodiscard]] constexpr const T *cend (const T (&array)[N]) noexcept
{
  return array + N;
}

template <typename T>
[[nodiscard]] constexpr const T *cend (initializer_list<T> values) noexcept
{
  return values.end ();
}

template <typename Container>
[[nodiscard]] constexpr auto data (Container &container)
    -> decltype (container.data ())
{
  return container.data ();
}

template <typename Container>
[[nodiscard]] constexpr auto data (const Container &container)
    -> decltype (container.data ())
{
  return container.data ();
}

template <typename T, size_t N>
[[nodiscard]] constexpr T *data (T (&array)[N]) noexcept
{
  return array;
}

template <typename T>
[[nodiscard]] constexpr const T *data (initializer_list<T> values) noexcept
{
  return values.begin ();
}

template <typename Container>
[[nodiscard]] constexpr auto empty (const Container &container)
    -> decltype (container.empty ())
{
  return container.empty ();
}

template <typename T, size_t N>
[[nodiscard]] constexpr bool empty (const T (&)[N]) noexcept
{
  return N == 0;
}

template <typename T>
[[nodiscard]] constexpr bool empty (initializer_list<T> values) noexcept
{
  return values.size () == 0;
}

template <typename Container>
[[nodiscard]] constexpr auto size (const Container &container)
    -> decltype (container.size ())
{
  return container.size ();
}

template <typename T, size_t N>
[[nodiscard]] constexpr size_t size (const T (&)[N]) noexcept
{
  return N;
}

template <typename T>
[[nodiscard]] constexpr size_t size (initializer_list<T> values) noexcept
{
  return values.size ();
}

template <typename Iterator>
constexpr void advance (Iterator &iterator, ptrdiff_t distance)
{
  if constexpr (requires { iterator += distance; })
    iterator += distance;
  else if (distance >= 0)
    for (; distance > 0; --distance)
      ++iterator;
  else
    for (; distance < 0; ++distance)
      --iterator;
}

template <typename Iterator>
[[nodiscard]] constexpr ptrdiff_t distance (Iterator first, Iterator last)
{
  if constexpr (requires { last - first; })
    return last - first;
  else
    {
      ptrdiff_t result = 0;
      for (; first != last; ++first)
        ++result;
      return result;
    }
}

template <typename Iterator>
[[nodiscard]] constexpr Iterator next (Iterator iterator,
                                       ptrdiff_t distance = 1)
{
  ktl::advance (iterator, distance);
  return iterator;
}

template <typename Iterator>
[[nodiscard]] constexpr Iterator prev (Iterator iterator,
                                       ptrdiff_t distance = 1)
{
  ktl::advance (iterator, -distance);
  return iterator;
}

template <typename Container>
[[nodiscard]] constexpr auto rbegin (Container &container)
    -> decltype (container.rbegin ())
{
  return container.rbegin ();
}

template <typename Container>
[[nodiscard]] constexpr auto rbegin (const Container &container)
    -> decltype (container.rbegin ())
{
  return container.rbegin ();
}

template <typename Container>
  requires (!requires (Container &value) { value.rbegin (); }
            && requires (Container &value) { value.begin (); value.end (); })
[[nodiscard]] constexpr auto rbegin (Container &container)
{
  using iterator_type = decltype (container.end ());
  return detail::reverse_iterator<iterator_type> (container.end ());
}

template <typename Container>
  requires (!requires (const Container &value) { value.rbegin (); }
            && requires (const Container &value) {
                 value.begin ();
                 value.end ();
               })
[[nodiscard]] constexpr auto rbegin (const Container &container)
{
  using iterator_type = decltype (container.end ());
  return detail::reverse_iterator<iterator_type> (container.end ());
}

template <typename T, size_t N>
[[nodiscard]] constexpr auto rbegin (T (&array)[N]) noexcept
{
  return detail::reverse_iterator<T *> (array + N);
}

template <typename Container>
[[nodiscard]] constexpr auto rend (Container &container)
    -> decltype (container.rend ())
{
  return container.rend ();
}

template <typename Container>
[[nodiscard]] constexpr auto rend (const Container &container)
    -> decltype (container.rend ())
{
  return container.rend ();
}

template <typename Container>
  requires (!requires (Container &value) { value.rend (); }
            && requires (Container &value) { value.begin (); value.end (); })
[[nodiscard]] constexpr auto rend (Container &container)
{
  using iterator_type = decltype (container.begin ());
  return detail::reverse_iterator<iterator_type> (container.begin ());
}

template <typename Container>
  requires (!requires (const Container &value) { value.rend (); }
            && requires (const Container &value) {
                 value.begin ();
                 value.end ();
               })
[[nodiscard]] constexpr auto rend (const Container &container)
{
  using iterator_type = decltype (container.begin ());
  return detail::reverse_iterator<iterator_type> (container.begin ());
}

template <typename T, size_t N>
[[nodiscard]] constexpr auto rend (T (&array)[N]) noexcept
{
  return detail::reverse_iterator<T *> (array);
}

template <typename Container>
[[nodiscard]] constexpr auto crbegin (const Container &container)
    -> decltype (ktl::rbegin (container))
{
  return ktl::rbegin (container);
}

template <typename T, size_t N>
[[nodiscard]] constexpr auto crbegin (const T (&array)[N]) noexcept
{
  return detail::reverse_iterator<const T *> (array + N);
}

template <typename Container>
[[nodiscard]] constexpr auto crend (const Container &container)
    -> decltype (ktl::rend (container))
{
  return ktl::rend (container);
}

template <typename T, size_t N>
[[nodiscard]] constexpr auto crend (const T (&array)[N]) noexcept
{
  return detail::reverse_iterator<const T *> (array);
}

} // namespace ktl

#endif // KTL_ITERATOR_H
