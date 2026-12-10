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

// FDT memory discovery using the shared address-cell and bus-range decoder.

#include <arch/fdt_mem.h>

namespace
{

// Append every fixed reg tuple for a RAM node or reserved-memory child.
// Return the first decoding/collector error so boot can discard this map.
[[nodiscard]] lx_status_t
collect_node_ranges (const devicetree::property_decoder &decoder,
                     pmm_boot_map &map, bool ram) noexcept
{
  const ktl::optional<devicetree::property_value> reg
      = decoder.find_property ("reg");
  if (!reg.has_value ())
    {

      // A dynamic reserved-memory request has no fixed interval to exclude.
      return !ram && decoder.find_property ("size").has_value ()
                 ? LX_ERR_NOT_SUPPORTED
                 : LX_ERR_INVALID_ARGS;
    }

  const ktl::optional<devicetree::reg_property> entries
      = reg->as_reg (decoder);
  if (!entries.has_value ())
    {
      return LX_ERR_INVALID_ARGS;
    }

  bool has_numa_node = false;
  uint8_t domain_id = 0;
  if (const ktl::optional<devicetree::property_value> node
      = decoder.find_property ("numa-node-id");
      node.has_value ())
    {
      const ktl::optional<uint32_t> proximity = node->as_u32 ();
      if (!proximity)
        {
          return LX_ERR_INVALID_ARGS;
        }

      lx::result<uint8_t> domain = map.domain_for (*proximity);
      if (domain.is_error ())
        {
          return domain.error_value ();
        }
      domain_id = domain.value ();
      has_numa_node = true;
    }

  for (size_t i = 0; i < entries->size (); ++i)
    {
      const devicetree::reg_property_element entry = (*entries)[i];
      const ktl::optional<uint64_t> address = entry.address ();
      const ktl::optional<uint64_t> length = entry.size ();
      if (!address || !length)
        {
          return LX_ERR_INVALID_ARGS;
        }

      const ktl::optional<uint64_t> physical
          = decoder.translate_address (*address);
      if (!physical)
        {
          return LX_ERR_OUT_OF_RANGE;
        }

      if (*length == 0)
        {
          continue;
        }

      lx_status_t status = ram ? map.add_ram (paddr_t{ *physical }, *length)
                               : map.reserve (paddr_t{ *physical }, *length);
      if (status != LX_OK)
        {
          return status;
        }

      if (ram && has_numa_node)
        {
          status = map.add_affinity (paddr_t{ *physical }, *length, domain_id);
          if (status != LX_OK)
            {
              return status;
            }
        }
    }

  return LX_OK;
}

} // namespace

lx_status_t
riscv_fdt_discover_memory (const devicetree::devicetree &dt,
                           pmm_boot_map &map) noexcept
{

  // The FDT reservation map applies independently of the node hierarchy.
  for (const devicetree::memory_reservation reservation :
       dt.memory_reservations ())
    {
      if (reservation.size != 0)
        {
          const lx_status_t status
              = map.reserve (paddr_t{ reservation.start }, reservation.size);
          if (status != LX_OK)
            {
              return status;
            }
        }
    }

  lx_status_t status = LX_OK;
  dt.walk (
      [&] (const devicetree::node_path &path,
           const devicetree::property_decoder &decoder)
        {
          if (status != LX_OK || !decoder.is_status_ok ())
            {
              return false;
            }

          const ktl::optional<devicetree::property_value> type
              = decoder.find_property ("device_type");
          const bool ram
              = type.has_value ()
                && type->as_string ()
                       == ktl::optional<ktl::string_view>{ "memory" };
          bool reserved = false;
          if (path.size () == 3)
            {
              devicetree::node_path::const_iterator parent = path.begin ();
              ++parent;
              reserved = parent->name () == "reserved-memory";
            }

          if (ram || reserved)
            {
              status = collect_node_ranges (decoder, map, ram);
            }

          return status == LX_OK;
        });

  return status;
}
