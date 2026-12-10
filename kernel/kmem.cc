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

// Nine page-sized object classes and direct Buddy allocation for large blocks.

#include <lume/kmem.h>

#include <uvm/physmap.h>
#include <ktl/algorithm.h>
#include <ktl/bit.h>

namespace
{

// Explicit-lifetime pool storage keeps kernel startup and exit tables empty.
constinit ktl::array<pool_cache, KMEM_NUM_CLASSES> g_kmem;
constinit bool g_kmem_ready = false;
constexpr ktl::array<ktl::string_view, KMEM_NUM_CLASSES> NAMES
    = { "kmem-16",  "kmem-32",   "kmem-64",   "kmem-128", "kmem-256",
        "kmem-512", "kmem-1024", "kmem-2048", "kmem-4096" };

// size is nonzero and at most PAGE_SIZE on this route.
[[nodiscard]] size_t
size_class (size_t size) noexcept
{
  return static_cast<size_t> (
             ktl::countr_zero (ktl::bit_ceil (ktl::max (size, size_t{ 16 }))))
         - 4;
}

// ceil(log2(ceil(size / PAGE_SIZE))) without overflowing a rounded size.
[[nodiscard]] uint8_t
large_order (size_t size) noexcept
{
  return static_cast<uint8_t> (ktl::bit_width ((size - 1) / PAGE_SIZE));
}

} // namespace

// ---- Boot publication and public allocation entry points ----

lx_status_t
kmem_init () noexcept
{
  if (g_kmem_ready)
    {
      return LX_OK;
    }

  lx_status_t status = pool_cache_bootstrap ();
  if (status != LX_OK)
    {
      return status;
    }

  for (size_t i = 0; i < KMEM_NUM_CLASSES; ++i)
    {
      const size_t size = size_t{ 16 } << i;
      status = g_kmem[i].init (NAMES[i], size, ktl::min (size, size_t{ 64 }));
      if (status != LX_OK)
        {
          return status;
        }
    }
  g_kmem_ready = true;
  return LX_OK;
}

lx::result<void *>
kmem_alloc (size_t size, alloc_flags flags) noexcept
{
  LX_ASSERT (!in_hard_irq ());
  if (!g_kmem_ready)
    {
      return lx::error (LX_ERR_BAD_STATE);
    }

  if (size == 0)
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  if (size <= PAGE_SIZE)
    {
      return g_kmem[size_class (size)].alloc (flags);
    }

  if (size > (PAGE_SIZE << PMM_MAX_ORDER))
    {
      return lx::error (LX_ERR_OUT_OF_RANGE);
    }

  lx::result<vm_page *> pages
      = pmm_alloc_pages (large_order (size), flags, true);
  if (pages.is_error ())
    {
      return pages.take_error ();
    }

  return lx::ok (phys_to_virt (page_to_paddr (pages.value ())));
}

void
kmem_free (void *ptr, size_t size) noexcept
{
  if (ptr == nullptr)
    {
      return;
    }

  LX_ASSERT (g_kmem_ready && size > 0 && size <= (PAGE_SIZE << PMM_MAX_ORDER));
  if (size <= PAGE_SIZE)
    {
      g_kmem[size_class (size)].free (ptr);
      return;
    }

  const paddr_t pa = virt_to_phys (ptr);
  LX_ASSERT (is_page_aligned (pa));
  vm_page *pg = paddr_to_page (pa);
  LX_ASSERT (pg != nullptr);
  pmm_free_pages (pg, large_order (size));
}
