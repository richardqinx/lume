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

#ifndef KTL_DETAIL_RANGES_VIEWS_H
#define KTL_DETAIL_RANGES_VIEWS_H

#include <ktl/detail/ranges_core.h>
#include <ktl/functional.h>
#include <ktl/iterator.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>

namespace ktl::ranges
{

template <typename Iter, typename Sent, typename Predicate>
class filter_view
{
public:
  class sentinel
  {
  public:
    constexpr explicit sentinel (Sent end) : m_end (end) {}

  private:
    Sent m_end;
    friend class filter_view;
  };

  class iterator
  {
  public:
    constexpr iterator (Iter current, Sent end, Predicate *predicate)
        : m_current (current), m_end (end), m_predicate (predicate)
    {
      satisfy ();
    }

    [[nodiscard]] constexpr decltype (auto) operator* () const
    {
      return *m_current;
    }

    constexpr iterator &operator++ ()
    {
      ++m_current;
      satisfy ();
      return *this;
    }

    [[nodiscard]] constexpr bool operator== (const sentinel &other) const
    {
      return m_current == other.m_end;
    }

    [[nodiscard]] constexpr bool operator!= (const sentinel &other) const
    {
      return !(*this == other);
    }

  private:
    constexpr void satisfy ()
    {
      while (m_current != m_end
             && !ktl::invoke (*m_predicate, *m_current))
        {
          ++m_current;
        }
    }

    Iter m_current;
    Sent m_end;
    Predicate *m_predicate;
  };

  constexpr filter_view (Iter first, Sent last, Predicate predicate)
      : m_begin (first), m_end (last), m_predicate (ktl::move (predicate))
  {
  }

  [[nodiscard]] constexpr iterator begin ()
  {
    return iterator (m_begin, m_end, &m_predicate);
  }

  [[nodiscard]] constexpr sentinel end () const { return sentinel (m_end); }

private:
  Iter m_begin;
  Sent m_end;
  Predicate m_predicate;
};

template <typename Iter, typename Sent>
class take_view
{
public:
  class sentinel
  {
  };

  class iterator
  {
  public:
    constexpr iterator (Iter current, Sent end, size_t remaining)
        : m_current (current), m_end (end), m_remaining (remaining)
    {
    }

    [[nodiscard]] constexpr decltype (auto) operator* () const
    {
      return *m_current;
    }

    constexpr iterator &operator++ ()
    {
      if (m_remaining != 0)
        {
          --m_remaining;
          ++m_current;
        }
      return *this;
    }

    [[nodiscard]] constexpr bool operator== (sentinel) const
    {
      return m_remaining == 0 || m_current == m_end;
    }

    [[nodiscard]] constexpr bool operator!= (sentinel other) const
    {
      return !(*this == other);
    }

  private:
    Iter m_current;
    Sent m_end;
    size_t m_remaining;
  };

  constexpr take_view (Iter first, Sent last, size_t count)
      : m_begin (first), m_end (last), m_count (count)
  {
  }

  [[nodiscard]] constexpr iterator begin () const
  {
    return iterator (m_begin, m_end, m_count);
  }

  [[nodiscard]] constexpr sentinel end () const { return {}; }

private:
  Iter m_begin;
  Sent m_end;
  size_t m_count;
};

template <typename Iter>
class reverse_view
{
public:
  using reverse_iterator = detail::reverse_iterator<Iter>;

  constexpr reverse_view (Iter first, Iter last)
      : m_begin (first), m_end (last)
  {
  }

  [[nodiscard]] constexpr reverse_iterator begin () const
  {
    return reverse_iterator (m_end);
  }

  [[nodiscard]] constexpr reverse_iterator end () const
  {
    return reverse_iterator (m_begin);
  }

private:
  Iter m_begin;
  Iter m_end;
};

template <typename W, typename Bound = W>
class iota_view
{
public:
  class sentinel
  {
  public:
    constexpr explicit sentinel (Bound bound) : m_bound (bound) {}

  private:
    Bound m_bound;
    friend class iota_view;
  };

  class iterator
  {
  public:
    constexpr explicit iterator (W value) : m_value (value) {}
    [[nodiscard]] constexpr W operator* () const { return m_value; }
    constexpr iterator &operator++ ()
    {
      ++m_value;
      return *this;
    }
    [[nodiscard]] constexpr bool operator== (sentinel end) const
    {
      return m_value == end.m_bound;
    }
    [[nodiscard]] constexpr bool operator!= (sentinel end) const
    {
      return !(*this == end);
    }

  private:
    W m_value;
  };

  constexpr iota_view (W start, Bound bound)
      : m_start (start), m_bound (bound)
  {
  }

  [[nodiscard]] constexpr iterator begin () const { return iterator (m_start); }
  [[nodiscard]] constexpr sentinel end () const { return sentinel (m_bound); }

private:
  W m_start;
  Bound m_bound;
};

template <typename Iter, typename Sent>
class enumerate_view
{
public:
  class sentinel
  {
  };

  class iterator
  {
  public:
    constexpr iterator (Iter current, Sent end, size_t index)
        : m_current (current), m_end (end), m_index (index)
    {
    }

    [[nodiscard]] constexpr auto operator* () const
    {
      return ktl::pair<size_t, decltype (*m_current)> (m_index, *m_current);
    }

    constexpr iterator &operator++ ()
    {
      ++m_current;
      ++m_index;
      return *this;
    }

    [[nodiscard]] constexpr bool operator== (sentinel) const
    {
      return m_current == m_end;
    }

    [[nodiscard]] constexpr bool operator!= (sentinel other) const
    {
      return !(*this == other);
    }

  private:
    Iter m_current;
    Sent m_end;
    size_t m_index;
  };

  constexpr enumerate_view (Iter first, Sent last)
      : m_begin (first), m_end (last)
  {
  }

  [[nodiscard]] constexpr iterator begin () const
  {
    return iterator (m_begin, m_end, 0);
  }

  [[nodiscard]] constexpr sentinel end () const { return {}; }

private:
  Iter m_begin;
  Sent m_end;
};

namespace views
{

template <typename Predicate>
class filter_closure
{
public:
  constexpr explicit filter_closure (Predicate predicate)
      : m_predicate (ktl::move (predicate))
  {
  }

  template <range R>
  [[nodiscard]] constexpr auto operator() (R &&range) const
  {
    return filter_view<iterator_t<R>, sentinel_t<R>, Predicate> (
        ktl::begin (range), ktl::end (range), m_predicate);
  }

private:
  Predicate m_predicate;
};

struct filter_fn
{
  template <typename Predicate>
  [[nodiscard]] constexpr auto operator() (Predicate &&predicate) const
  {
    return filter_closure<ktl::decay_t<Predicate>> (
        ktl::forward<Predicate> (predicate));
  }

  template <range R, typename Predicate>
  [[nodiscard]] constexpr auto operator() (R &&range, Predicate &&predicate) const
  {
    return (*this) (ktl::forward<Predicate> (predicate)) (
        ktl::forward<R> (range));
  }
};

inline constexpr filter_fn filter{};

template <typename R>
concept viewable_range = range<R>;

template <typename R, typename Closure>
  requires requires (Closure closure, R &&range) {
    closure (ktl::forward<R> (range));
  }
[[nodiscard]] constexpr auto operator| (R &&range, Closure closure)
{
  return closure (ktl::forward<R> (range));
}

struct take_fn
{
  struct closure
  {
    size_t count;
    template <range R>
    [[nodiscard]] constexpr auto operator() (R &&range) const
    {
      return take_view<iterator_t<R>, sentinel_t<R>> (
          ktl::begin (range), ktl::end (range), count);
    }
  };

  [[nodiscard]] constexpr closure operator() (size_t count) const
  {
    return {count};
  }

  template <range R>
  [[nodiscard]] constexpr auto operator() (R &&range, size_t count) const
  {
    return closure{count} (ktl::forward<R> (range));
  }
};

inline constexpr take_fn take{};

struct drop_fn
{
  struct closure
  {
    size_t count;
    template <range R>
    [[nodiscard]] constexpr auto operator() (R &&range) const
    {
      auto first = ktl::begin (range);
      auto last = ktl::end (range);
      for (size_t i = 0; i < count && first != last; ++i)
        {
          ++first;
        }
      return subrange<decltype (first), decltype (last)> (first, last);
    }
  };

  [[nodiscard]] constexpr closure operator() (size_t count) const
  {
    return {count};
  }

  template <range R>
  [[nodiscard]] constexpr auto operator() (R &&range, size_t count) const
  {
    return closure{count} (ktl::forward<R> (range));
  }
};

inline constexpr drop_fn drop{};

struct reverse_fn
{
  template <range R>
    requires is_same_v<iterator_t<R>, sentinel_t<R>>
  [[nodiscard]] constexpr auto operator() (R &&range) const
  {
    return reverse_view<iterator_t<R>> (ktl::begin (range), ktl::end (range));
  }
};

inline constexpr reverse_fn reverse{};

struct iota_fn
{
  template <typename W, typename Bound>
  [[nodiscard]] constexpr auto operator() (W start, Bound bound) const
  {
    return iota_view<W, Bound> (start, bound);
  }
};

inline constexpr iota_fn iota{};

struct enumerate_fn
{
  template <range R>
  [[nodiscard]] constexpr auto operator() (R &&range) const
  {
    return enumerate_view<iterator_t<R>, sentinel_t<R>> (
        ktl::begin (range), ktl::end (range));
  }
};

inline constexpr enumerate_fn enumerate{};

} // namespace views

} // namespace ktl::ranges

#endif // KTL_RANGES_VIEWS_H
