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
// Single-pass multi-matcher framework for devicetree traversal.
// Adapted from Zircon's lib/devicetree/matcher.h.

#ifndef DEVICETREE_MATCHER_H
#define DEVICETREE_MATCHER_H

#include <lib/devicetree/devicetree.h>
#include <lib/devicetree/internal/matcher.h>
#include <ktl/algorithm.h>
#include <ktl/array.h>
#include <ktl/concepts.h>
#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>
#include <lume/assert.h>

namespace devicetree
{

enum class scan_state : uint8_t
{
  DONE,
  DONE_WITH_SUBTREE,
  ACTIVE,
  NEEDS_PATH_RESOLUTION,
};

template <typename T>
concept unsigned_integral_constant
    = ktl::unsigned_integral<ktl::remove_reference_t<T>>
      && ktl::is_const_v<ktl::remove_reference_t<T>>;

template <typename MatcherType>
concept matcher_impl = requires (MatcherType m, const node_path &path,
                                 const property_decoder &decoder,
                                 ktl::string_view error_msg) {
  { MatcherType::MAX_SCANS } -> unsigned_integral_constant;
  { ktl::integral_constant<size_t, MatcherType::MAX_SCANS>{} };
  { m.on_node (path, decoder) } -> ktl::same_as<scan_state>;
  { m.on_subtree (path) } -> ktl::convertible_to<scan_state>;
  { m.on_scan () } -> ktl::convertible_to<scan_state>;
  { m.on_done () };
  { m.on_error (error_msg) } -> ktl::same_as<void>;
} && MatcherType::MAX_SCANS > 0;

template <typename T>
concept matcher = matcher_impl<ktl::decay_t<T>>;

template <typename T>
concept ok_node_matcher = matcher<T> && requires {
  { ktl::bool_constant<ktl::decay_t<T>::MATCH_OK_NODES_ONLY>{} };
} && ktl::decay_t<T>::MATCH_OK_NODES_ONLY;

template <matcher... Matchers>
[[nodiscard]] constexpr bool
match (const devicetree &dt, Matchers &&...matchers)
{
  using internal::alias_matcher;
  using internal::for_each_matcher;
  using internal::matcher_visit;
  static_assert (matcher<alias_matcher>);

  alias_matcher alias_m;

  constexpr size_t MAX_SCAN_FOR_MATCHERS = [] ()
    {
      constexpr ktl::array<size_t, sizeof...(Matchers)> scans
          = { internal::get_max_scans<Matchers> ()... };
      size_t max_val = 0;
      for (const size_t s : scans)
        {
          if (s > max_val)
            {
              max_val = s;
            }
        }
      return max_val + 1;
    }();

  ktl::array<matcher_visit, sizeof...(Matchers) + 1> visit_state{};

  auto visit_and_prune
      = [&visit_state, &alias_m,
         &matchers...] (const node_path &path, const property_decoder &decoder)
    {
      auto on_each_matcher
          = [&visit_state, &path, &decoder]<typename MatcherT> (MatcherT &m,
                                                                size_t index)
        {
          auto &m_state = visit_state[index];
          if (m_state.state () == scan_state::ACTIVE)
            {
              if constexpr (ok_node_matcher<MatcherT>)
                {
                  if (!decoder.is_status_ok ())
                    {
                      m_state.set_state (scan_state::DONE_WITH_SUBTREE);
                      m_state.prune (path);
                      return;
                    }
                }
              m_state.set_state (m.on_node (path, decoder));
              if (m_state.state () == scan_state::DONE_WITH_SUBTREE)
                {
                  m_state.prune (path);
                }
            }
        };
      for_each_matcher (on_each_matcher, matchers..., alias_m);
      return ktl::any_of (
          visit_state.begin (), visit_state.end (),
          [] (const auto &st)
            {
              return st.state () == scan_state::ACTIVE
                     || st.state () == scan_state::NEEDS_PATH_RESOLUTION;
            });
    };

  auto unprune = [&visit_state, &matchers...,
                  &alias_m] (const node_path &path, const property_decoder &)
    {
      for_each_matcher (
          [&visit_state, &path] (auto &m, size_t index)
            {
              const scan_state st = visit_state[index].state ();
              if (st == scan_state::ACTIVE)
                {
                  const scan_state subtree_state = m.on_subtree (path);
                  visit_state[index].set_state (
                      subtree_state == scan_state::DONE_WITH_SUBTREE
                          ? scan_state::ACTIVE
                          : subtree_state);
                  LX_ASSERT (visit_state[index].state ()
                             != scan_state::NEEDS_PATH_RESOLUTION);
                }
              visit_state[index].unprune (path);
            },
          matchers..., alias_m);
    };

  auto on_scan = [] (auto &states, auto &...ms)
    {
      for_each_matcher (
          [&states] (auto &m, size_t index)
            {
              if (states[index].state () != scan_state::DONE
                  && states[index].state ()
                         != scan_state::NEEDS_PATH_RESOLUTION)
                {
                  states[index].set_state (m.on_scan ());
                }
            },
          ms...);
    };

  auto on_done = [] (auto &states, auto &...ms)
    {
      for_each_matcher (
          [&states] (auto &m, size_t index)
            {
              if (states[index].state () == scan_state::DONE)
                {
                  m.on_done ();
                }
            },
          ms...);
    };

  enum class scan_result
  {
    MATCHERS_DONE,
    MATCHERS_PENDING,
    MATCHERS_WITH_ERROR,
  };

  auto all_matchers_done
      = [&visit_state] (size_t current_scan, auto &...ms) -> scan_result
    {
      size_t error_count = 0;
      size_t finished_count = 0;
      for_each_matcher (
          [&error_count, &finished_count, &visit_state,
           current_scan] (auto &m, size_t index)
            {
              using matcher_type = ktl::decay_t<decltype (m)>;
              if (visit_state[index].state () != scan_state::DONE)
                {
                  if (current_scan > 0
                      && visit_state[index].state ()
                             == scan_state::NEEDS_PATH_RESOLUTION)
                    {
                      m.on_error (
                          "Matcher failed to resolve path after first scan.");
                      ++error_count;
                    }
                  else if (current_scan
                           >= (matcher_type::MAX_SCANS
                               + visit_state[index].extra_alias_scan () - 1))
                    {
                      m.on_error (
                          "Matcher failed to reach completion within the "
                          "requested scan count.");
                      ++error_count;
                    }
                  return;
                }
              ++finished_count;
            },
          ms...);

      if (finished_count == sizeof...(ms))
        {
          return scan_result::MATCHERS_DONE;
        }
      if (error_count == 0)
        {
          return scan_result::MATCHERS_PENDING;
        }
      return scan_result::MATCHERS_WITH_ERROR;
    };

  for (size_t i = 0; i < MAX_SCAN_FOR_MATCHERS; ++i)
    {
      dt.walk (visit_and_prune, unprune);
      on_scan (visit_state, matchers..., alias_m);

      if (const auto res = all_matchers_done (i, matchers...);
          res != scan_result::MATCHERS_PENDING)
        {
          on_done (visit_state, matchers...);
          return res == scan_result::MATCHERS_DONE;
        }

      if (i == 0)
        {
          for (auto &st : visit_state)
            {
              if (st.state () == scan_state::NEEDS_PATH_RESOLUTION)
                {
                  st.set_state (scan_state::ACTIVE);
                }
            }
        }
    }

  return true;
}

} // namespace devicetree

#endif // DEVICETREE_MATCHER_H
