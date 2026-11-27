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
// Architecture-independent CPU topology registry.

#include <ktl/array.h>
#include <lume/cpu.h>

namespace
{

// Standard POSIX errno values (avoiding direct Linux UAPI dependency here).
constexpr int ERR_EXISTS = -17;
constexpr int ERR_INVAL = -22;
constexpr int ERR_NOSPC = -28;

constinit ktl::array<cpu_info, LUME_MAX_CPUS> g_cpus{};
constinit cpu_mask g_present_mask{};
constinit cpu_mask g_online_mask{};
constinit cpu_id_t g_next_secondary_id = 1;

} // namespace

kbl::result<cpu_id_t, int>
cpu_register (u64 hardware_id, bool is_boot_cpu)
{
  // Reject duplicate hardware IDs.
  if (cpu_from_hardware_id (hardware_id) != nullptr)
    {
      return kbl::err (ERR_EXISTS);
    }

  cpu_id_t id = CPU_ID_INVALID;
  if (is_boot_cpu)
    {
      if (g_present_mask.test (0))
        {
          return kbl::err (ERR_EXISTS);
        }
      id = 0;
    }
  else
    {
      if (g_next_secondary_id >= LUME_MAX_CPUS)
        {
          return kbl::err (ERR_NOSPC);
        }
      id = g_next_secondary_id++;
    }

  cpu_info &info = g_cpus[id];
  info.logical_id = id;
  info.hardware_id = hardware_id;
  info.state = cpu_state::PRESENT;
  info.is_boot_cpu = is_boot_cpu;

  g_present_mask.set (id);
  return id;
}

kbl::result<void, int>
cpu_mark_online (cpu_id_t logical_id)
{
  if (logical_id >= LUME_MAX_CPUS || !g_present_mask.test (logical_id))
    {
      return kbl::err (ERR_INVAL);
    }

  g_cpus[logical_id].state = cpu_state::ONLINE;
  g_online_mask.set (logical_id);
  return kbl::ok ();
}

const cpu_info *
cpu_get (cpu_id_t logical_id)
{
  if (logical_id >= LUME_MAX_CPUS || !g_present_mask.test (logical_id))
    {
      return nullptr;
    }
  return &g_cpus[logical_id];
}

const cpu_info *
cpu_from_hardware_id (u64 hardware_id)
{
  for (cpu_id_t id = 0; id < LUME_MAX_CPUS; ++id)
    {
      if (g_present_mask.test (id) && g_cpus[id].hardware_id == hardware_id)
        {
          return &g_cpus[id];
        }
    }
  return nullptr;
}

size_t
cpu_present_count ()
{
  return g_present_mask.count ();
}

size_t
cpu_online_count ()
{
  return g_online_mask.count ();
}

const cpu_mask &
cpu_present_mask ()
{
  return g_present_mask;
}

const cpu_mask &
cpu_online_mask ()
{
  return g_online_mask;
}

void
cpu_registry_reset ()
{
  for (cpu_id_t id = 0; id < LUME_MAX_CPUS; ++id)
    {
      g_cpus[id] = cpu_info{};
    }
  g_present_mask.reset ();
  g_online_mask.reset ();
  g_next_secondary_id = 1;
}
