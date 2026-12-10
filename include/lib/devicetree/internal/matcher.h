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
// Internal matcher orchestration helpers for devicetree::match().
// Adapted from Zircon's lib/devicetree/internal/matcher.h.

#ifndef DEVICETREE_INTERNAL_MATCHER_H
#define DEVICETREE_INTERNAL_MATCHER_H

#include <lib/devicetree/devicetree.h>
#include <ktl/string_view.h>
#include <ktl/tuple.h>
#include <ktl/type_traits.h>
#include <ktl/utility.h>
#include <stddef.h>
#include <stdint.h>

namespace devicetree
{

enum class scan_state : uint8_t;

namespace internal
{

// Each invocation must have the same result type, regardless of matcher type.
template <typename Visitor, typename... Matchers>
using visitor_result_type = ktl::invoke_result_t<
    Visitor, ktl::tuple_element_t<0, ktl::tuple<Matchers...>>, size_t>;

// Visit each matcher together with its zero-based index in the argument pack.
template <typename Visitor, size_t... Is, typename... Matchers>
constexpr void
for_each_matcher_impl (Visitor &&visitor, ktl::index_sequence<Is...>,
                       Matchers &&...matchers)
{
  // A void visitor cannot initialize an array element. Wrap it in a callable
  // returning true so initializer evaluation orders the calls left to right.
  auto wrapper = [&] (auto &matcher, size_t index) -> bool
    {
      visitor (matcher, index);
      return true;
    };
  [[maybe_unused]] bool res[] = { wrapper (matchers, Is)... };
}

template <typename Visitor, typename... Matchers>
constexpr void
for_each_matcher (Visitor &&visitor, Matchers &&...matchers)
{
  static_assert ((... && ktl::is_invocable_v<Visitor, Matchers, size_t>),
                 "Visitor must be invocable with each matcher and index");
  static_assert (
      (...
       && ktl::is_same_v<visitor_result_type<Visitor, Matchers...>,
                         ktl::invoke_result_t<Visitor, Matchers, size_t>>),
      "Visitor must return the same type for all matchers");
  for_each_matcher_impl (ktl::forward<Visitor> (visitor),
                         ktl::make_index_sequence<sizeof...(Matchers)>{},
                         ktl::forward<Matchers> (matchers)...);
}

// State held by match(), independently for each matcher: active, suspended for
// a subtree, awaiting aliases, or finished. The mark borrows a walk node.
template <typename ScanState> class matcher_visit_impl
{
public:
  constexpr matcher_visit_impl () noexcept = default;
  constexpr matcher_visit_impl (const matcher_visit_impl &) noexcept = default;
  constexpr matcher_visit_impl &operator= (const matcher_visit_impl &) noexcept
      = default;

  explicit constexpr matcher_visit_impl (ScanState state) noexcept
      : m_state (state)
  {
  }

  [[nodiscard]] constexpr ScanState
  state () const noexcept
  {
    return m_state;
  }

  constexpr void
  set_state (ScanState state) noexcept
  {
    m_state = state;
    if (m_state == ScanState::NEEDS_PATH_RESOLUTION)
      {
        m_extra_alias_scan = 1;
      }
  }

  // Suppress callbacks within the current node's subtree.
  void
  prune (const node_path &path) noexcept
  {
    m_mark = &path.back ();
  }

  // Resume callbacks when leaving exactly the subtree marked by prune().
  void
  unprune (const node_path &path) noexcept
  {
    if (m_mark == &path.back ())
      {
        *this = matcher_visit_impl{};
      }
  }

  // An attempted alias resolution earns one additional scan.
  [[nodiscard]] constexpr size_t
  extra_alias_scan () const noexcept
  {
    return m_extra_alias_scan;
  }

private:
  ScanState m_state = ScanState::ACTIVE;
  const node *m_mark = nullptr;
  size_t m_extra_alias_scan = 0;
};

using matcher_visit = matcher_visit_impl<scan_state>;

template <typename Matcher>
[[nodiscard]] constexpr size_t
get_max_scans () noexcept
{
  using matcher_type = ktl::decay_t<Matcher>;
  return matcher_type::MAX_SCANS;
}

// Keep /aliases reachable even if no user matcher can progress without it.
// Discovery must finish within one walk, whether /aliases exists or not.
class alias_matcher
{
public:
  static constexpr size_t MAX_SCANS = 1;

  scan_state on_node (const node_path &path, const property_decoder &decoder);
  scan_state on_scan ();
  scan_state on_subtree (const node_path &path);
  void
  on_done ()
  {
  }
  void on_error (ktl::string_view error);
};

} // namespace internal
} // namespace devicetree

#endif // DEVICETREE_INTERNAL_MATCHER_H
