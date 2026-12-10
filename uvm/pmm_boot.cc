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

// Boot RAM normalization and self-hosted vm_page descriptor allocation.

#include <uvm/pmm.h>

#include <uvm/physmap.h>
#include <ktl/algorithm.h>
#include <ktl/new.h>

namespace
{

// Merge byte intervals before reservation subtraction. Affinity ranges are
// handled separately because overlapping domains have different semantics.
void
normalize (ktl::array<pmm_memory_range, pmm_boot_map::MAX_RANGES> &ranges,
           size_t &count) noexcept
{
  ktl::sort (ranges.begin (), ranges.begin () + count,
             [] (const pmm_memory_range &a, const pmm_memory_range &b)
               { return a.start < b.start; });
  size_t used = 0;
  for (size_t i = 0; i < count; ++i)
    {
      if (used != 0 && ranges[i].start <= ranges[used - 1].end)
        {
          ranges[used - 1].end
              = ktl::max (ranges[used - 1].end, ranges[i].end);
        }
      else
        {
          ranges[used++] = ranges[i];
        }
    }
  count = used;
}

// Largest U satisfying U + ceil(U * sizeof(vm_page) / PAGE_SIZE) <= total.
// Binary search avoids a fixed-point oscillation at descriptor-page edges.
[[nodiscard]] size_t
usable_page_count (size_t total_pages) noexcept
{
  size_t low = 0;
  size_t high = total_pages;
  while (low < high)
    {
      const size_t candidate = low + (high - low + 1) / 2;
      const size_t descriptor_pages
          = (candidate * sizeof (vm_page) + PAGE_SIZE - 1) / PAGE_SIZE;
      if (descriptor_pages <= total_pages - candidate)
        {
          low = candidate;
        }
      else
        {
          high = candidate - 1;
        }
    }

  return low;
}

} // namespace

// ---- Firmware interval collection ----

lx_status_t
pmm_boot_map::add (ktl::array<pmm_memory_range, MAX_RANGES> &ranges,
                   size_t &count, paddr_t start, size_t length,
                   uint8_t domain_id) noexcept
{
  if (m_finalized)
    {
      return LX_ERR_BAD_STATE;
    }

  if (length == 0 || length > UINTPTR_MAX - start.value ()
      || domain_id >= MAX_NUMA_DOMAINS)
    {
      return LX_ERR_INVALID_ARGS;
    }

  if (count == MAX_RANGES)
    {
      return LX_ERR_NO_RESOURCES;
    }
  ranges[count++] = { start.value (), start.value () + length, domain_id };
  return LX_OK;
}

lx_status_t
pmm_boot_map::add_ram (paddr_t start, size_t length) noexcept
{
  return add (m_ram, m_ram_count, start, length, 0);
}

lx_status_t
pmm_boot_map::reserve (paddr_t start, size_t length) noexcept
{
  return add (m_reserved, m_reserved_count, start, length, 0);
}

lx_status_t
pmm_boot_map::add_affinity (paddr_t start, size_t length,
                            uint8_t domain_id) noexcept
{
  return add (m_affinity, m_affinity_count, start, length, domain_id);
}

lx::result<uint8_t>
pmm_boot_map::domain_for (uint32_t proximity) noexcept
{
  for (size_t i = 0; i < m_domain_count; ++i)
    {
      if (m_proximity[i] == proximity)
        {
          return lx::ok (static_cast<uint8_t> (i));
        }
    }

  if (m_domain_count == MAX_NUMA_DOMAINS)
    {
      return lx::error (LX_ERR_NO_RESOURCES);
    }
  m_proximity[m_domain_count] = proximity;
  return lx::ok (static_cast<uint8_t> (m_domain_count++));
}

// ---- Reservation subtraction and descriptor self-bootstrap ----

lx_status_t
pmm_boot_map::finalize_and_register () noexcept
{
  if (m_finalized || pmm_physseg_count () != 0)
    {
      return LX_ERR_BAD_STATE;
    }

  normalize (m_ram, m_ram_count);
  normalize (m_reserved, m_reserved_count);
  for (size_t i = 0; i < m_affinity_count; ++i)
    {
      const pmm_memory_range &a = m_affinity[i];
      for (size_t j = 0; j < i; ++j)
        {
          const pmm_memory_range &b = m_affinity[j];
          if (a.start < b.end && b.start < a.end && a.domain_id != b.domain_id)
            {
              return LX_ERR_ALREADY_EXISTS;
            }
        }
    }

  // Sweep every reservation/affinity boundary before rounding inward to
  // whole pages. Adjacent pieces merge only when their domains agree.
  ktl::array<pmm_memory_range, MAX_PHYSSEGS> plan{};
  size_t used = 0;
  for (size_t i = 0; i < m_ram_count; ++i)
    {
      uintptr_t cursor = m_ram[i].start;
      const uintptr_t end = m_ram[i].end;
      while (cursor < end)
        {
          bool reserved = false;
          uintptr_t next = end;
          uint8_t domain = 0;
          for (size_t j = 0; j < m_reserved_count; ++j)
            {
              const pmm_memory_range &r = m_reserved[j];
              if (r.start <= cursor && cursor < r.end)
                {
                  reserved = true;
                  next = ktl::min (next, r.end);
                }
              else if (r.start > cursor)
                {
                  next = ktl::min (next, r.start);
                }
            }

          for (size_t j = 0; j < m_affinity_count; ++j)
            {
              const pmm_memory_range &a = m_affinity[j];
              if (a.start <= cursor && cursor < a.end)
                {
                  domain = a.domain_id;
                  next = ktl::min (next, a.end);
                }
              else if (a.start > cursor)
                {
                  next = ktl::min (next, a.start);
                }
            }

          if (!reserved)
            {
              if (cursor > UINTPTR_MAX - (PAGE_SIZE - 1))
                {
                  return LX_ERR_OUT_OF_RANGE;
                }

              const uintptr_t first
                  = (cursor + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
              const uintptr_t last = next & ~(PAGE_SIZE - 1);
              if (first < last)
                {
                  if (used != 0 && plan[used - 1].end == first
                      && plan[used - 1].domain_id == domain)
                    {
                      plan[used - 1].end = last;
                    }
                  else
                    {
                      if (used == MAX_PHYSSEGS)
                        {
                          return LX_ERR_NO_RESOURCES;
                        }
                      plan[used++] = { first, last, domain };
                    }
                }
            }
          cursor = next;
        }
    }

  // Drop tiny sub-2-page fragments that cannot self-host a descriptor page.
  size_t usable_segments = 0;
  for (size_t i = 0; i < used; ++i)
    {
      const pmm_memory_range &r = plan[i];
      const size_t total_pages = (r.end - r.start) / PAGE_SIZE;
      if (usable_page_count (total_pages) != 0)
        {
          plan[usable_segments++] = r;
        }
    }

  if (usable_segments == 0)
    {
      return LX_ERR_NO_MEMORY;
    }

  // Metadata describes usable pages only. A possible rounding remainder
  // stays excluded, since another payload page would require more metadata.
  pmm_reset_for_boot ();
  for (size_t i = 0; i < usable_segments; ++i)
    {
      const pmm_memory_range &r = plan[i];
      const size_t total_pages = (r.end - r.start) / PAGE_SIZE;
      const size_t count = usable_page_count (total_pages);
      const size_t metadata_pages
          = (count * sizeof (vm_page) + PAGE_SIZE - 1) / PAGE_SIZE;
      vm_page *descriptors
          = static_cast<vm_page *> (phys_to_virt (paddr_t{ r.start }));
      const uint64_t start = r.start / PAGE_SIZE + metadata_pages;
      for (size_t n = 0; n < count; ++n)
        {
          ::new (static_cast<void *> (descriptors + n)) vm_page{};
        }

      const lx_status_t status = pmm_register_region (
          pfn_t{ start }, pfn_t{ start + count }, descriptors, r.domain_id);
      if (status != LX_OK)
        {
          return status;
        }
    }
  m_finalized = true;
  return LX_OK;
}
