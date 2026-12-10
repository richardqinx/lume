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

// Buddy lists and their summary bitmap are mutated together under 4b2.

#include <uvm/pmm.h>

#include <string.h>

#include <uvm/physmap.h>
#include <kbl/auto_lock.h>
#include <ktl/bit.h>
#include <ktl/algorithm.h>

constinit ktl::array<physseg, MAX_PHYSSEGS> g_physsegs{};
constinit ktl::array<pmm_domain, MAX_NUMA_DOMAINS> g_pmm_domains{};
namespace
{

// ---- Boot publication and cross-domain waiter ordering ----

constinit uint32_t g_segment_count = 0;
constinit bool g_initialized = false;

// These SC atomics pair waiter publication with a free in any NUMA domain.
// Domain-local counts and queue handoff remain serialized by dom.lock.
constinit ktl::atomic<uint64_t> g_free_epoch{ 0 };
constinit ktl::atomic<uint32_t> g_total_waiters{ 0 };
constexpr buddy_page_flags FREE_HEAD
    = buddy_page_flags::FREE | buddy_page_flags::BUDDY_HEAD;

// ---- Buddy list and metadata helpers (Level 4b2) ----

// Publish a complete free block and its non-empty summary bit together.
void
pmm_push_free_locked (pmm_domain &dom, vm_page *head, uint8_t order) noexcept
    TA_REQ (dom.lock)
{
  const uint64_t count = uint64_t{ 1 } << order;
  for (uint64_t i = 0; i < count; ++i)
    {
      vm_page &pg = head[i];
      pg.buddy_order = i == 0 ? order : 0;
      pg.buddy_flags
          = i == 0 ? FREE_HEAD
                   : buddy_page_flags::FREE | buddy_page_flags::BUDDY_TAIL;
      pg.owner.compound_head = i == 0 ? nullptr : head;
    }
  dom.free_lists[order]->push_front (head);
  dom.non_empty_mask |= uint32_t{ 1 } << order;
}

vm_page *
pmm_pop_free_locked (pmm_domain &dom, uint8_t order) noexcept TA_REQ (dom.lock)
{
  vm_page *head = dom.free_lists[order]->pop_front ();
  LX_ASSERT (head != nullptr);
  if (dom.free_lists[order]->is_empty ())
    {
      dom.non_empty_mask &= ~(uint32_t{ 1 } << order);
    }

  return head;
}

void
pmm_remove_free_locked (pmm_domain &dom, vm_page *head, uint8_t order) noexcept
    TA_REQ (dom.lock)
{
  dom.free_lists[order]->erase (*head);
  if (dom.free_lists[order]->is_empty ())
    {
      dom.non_empty_mask &= ~(uint32_t{ 1 } << order);
    }
}

vm_page *
try_alloc (pmm_domain &dom, uint8_t order, bool raw) noexcept
{
  kbl::auto_lock guard (&dom.lock);
  const uint32_t available = dom.non_empty_mask >> order;
  if (available == 0)
    {
      return nullptr;
    }

  uint8_t found = static_cast<uint8_t> (order + ktl::countr_zero (available));
  vm_page *head = pmm_pop_free_locked (dom, found);

  // Return each unused upper half through the same bitmap/list helper.
  while (found > order)
    {
      --found;
      pmm_push_free_locked (dom, head + (uint64_t{ 1 } << found), found);
    }

  // Initialize every allocated tail before making the block caller-owned.
  for (uint64_t i = 0; i < (uint64_t{ 1 } << order); ++i)
    {
      vm_page &pg = head[i];
      pg.flags = page_flags::NONE;
      pg.pqflags = page_qflags::NONE;
      pg.buddy_order = i == 0 ? order : 0;
      pg.buddy_flags = i == 0 ? (order == 0 ? buddy_page_flags::NONE
                                            : buddy_page_flags::COMPOUND_HEAD)
                              : buddy_page_flags::COMPOUND_TAIL;
      if (i == 0 && raw)
        {
          pg.buddy_flags |= buddy_page_flags::KERNEL_RAW;
        }
      pg.owner.compound_head = i == 0 ? nullptr : head;
      pg.slab_meta = 0;
      pg.exec_write_gen = 0;
    }
  dom.free_pages -= uint64_t{ 1 } << order;
  return head;
}

} // namespace

// ---- Physical identity and boot registration ----

uint32_t
pmm_physseg_count () noexcept
{
  return g_segment_count;
}

pfn_t
page_to_pfn (const vm_page *pg) noexcept
{
  LX_ASSERT (pg != nullptr && pg->seg_id < g_segment_count);
  const physseg &seg = g_physsegs[pg->seg_id];
  const ptrdiff_t idx = pg - seg.pages;
  LX_ASSERT (idx >= 0
             && static_cast<uint64_t> (idx)
                    < seg.end_pfn.value () - seg.start_pfn.value ());
  return pfn_t{ seg.start_pfn.value () + static_cast<uint64_t> (idx) };
}

paddr_t
page_to_paddr (const vm_page *pg) noexcept
{
  return pfn_to_paddr (page_to_pfn (pg));
}

vm_page *
pfn_to_page (pfn_t pfn) noexcept
{
  size_t lo = 0;
  size_t hi = g_segment_count;
  while (lo < hi)
    {
      const size_t mid = lo + (hi - lo) / 2;
      const physseg &seg = g_physsegs[mid];
      if (pfn.value () < seg.start_pfn.value ())
        {
          hi = mid;
        }
      else if (pfn.value () >= seg.end_pfn.value ())
        {
          lo = mid + 1;
        }
      else
        {
          return seg.pages + (pfn.value () - seg.start_pfn.value ());
        }
    }

  return nullptr;
}

vm_page *
paddr_to_page (paddr_t pa) noexcept
{
  return pfn_to_page (paddr_to_pfn (pa));
}

void
pmm_reset_for_boot () noexcept
{
  for (pmm_domain &dom : g_pmm_domains)
    {
      kbl::auto_lock guard (&dom.lock);
      for (uint8_t order = 0; order < PMM_NUM_ORDERS; ++order)
        {
          if (g_initialized)
            {
              while (!dom.free_lists[order]->is_empty ())
                {
                  (void)pmm_pop_free_locked (dom, order);
                }
            }
          else
            {
              dom.free_lists[order].initialize ();
            }
        }

      LX_ASSERT (dom.waiter_count == 0);
      dom.total_pages = 0;
      dom.free_pages = 0;
      dom.non_empty_mask = 0;
    }
  g_segment_count = 0;
  g_physsegs = {};
  g_free_epoch.store (0, ktl::memory_order_relaxed);
  g_total_waiters.store (0, ktl::memory_order_relaxed);
  g_initialized = true;
}

lx_status_t
pmm_register_region (pfn_t start, pfn_t end, vm_page *pages,
                     uint8_t domain_id) noexcept
{
  if (!g_initialized || pages == nullptr || start.value () >= end.value ()
      || domain_id >= MAX_NUMA_DOMAINS
      || end.value () > UINTPTR_MAX / PAGE_SIZE)
    {
      return LX_ERR_INVALID_ARGS;
    }

  if (g_segment_count == MAX_PHYSSEGS)
    {
      return LX_ERR_NO_RESOURCES;
    }

  size_t pos = 0;
  while (pos < g_segment_count
         && g_physsegs[pos].start_pfn.value () < start.value ())
    {
      ++pos;
    }

  if ((pos > 0 && g_physsegs[pos - 1].end_pfn.value () > start.value ())
      || (pos < g_segment_count
          && end.value () > g_physsegs[pos].start_pfn.value ()))
    {
      return LX_ERR_ALREADY_EXISTS;
    }

  // Insertion is boot-only. Repair descriptor indices for shifted segments
  // before the registry becomes visible to concurrent, lockless readers.
  for (size_t i = g_segment_count; i > pos; --i)
    {
      g_physsegs[i] = g_physsegs[i - 1];
      g_physsegs[i].seg_id = static_cast<uint8_t> (i);
      physseg &segment = g_physsegs[i];
      for (uint64_t j = 0;
           j < segment.end_pfn.value () - segment.start_pfn.value (); ++j)
        {
          segment.pages[j].seg_id = segment.seg_id;
        }
    }
  g_physsegs[pos]
      = { start, end, pages, static_cast<uint8_t> (pos), domain_id };
  ++g_segment_count;

  for (uint64_t i = 0; i < end.value () - start.value (); ++i)
    {
      pages[i].seg_id = static_cast<uint8_t> (pos);
      pages[i].domain_id = domain_id;
    }

  // Decompose [start, end) into maximal naturally aligned Buddy blocks.
  pmm_domain &dom = g_pmm_domains[domain_id];
  kbl::auto_lock guard (&dom.lock);
  for (uint64_t pfn = start.value (); pfn < end.value ();)
    {
      uint8_t order = PMM_MAX_ORDER;
      while ((pfn & ((uint64_t{ 1 } << order) - 1)) != 0
             || (uint64_t{ 1 } << order) > end.value () - pfn)
        {
          --order;
        }

      pmm_push_free_locked (dom, pages + (pfn - start.value ()), order);
      pfn += uint64_t{ 1 } << order;
    }

  dom.total_pages += end.value () - start.value ();
  dom.free_pages += end.value () - start.value ();
  return LX_OK;
}

// ---- Allocation, full-block validation, and release ----

bool
uvm_pages_can_free_block (const vm_page *head, uint8_t order) noexcept
{
  if (head == nullptr || order == 0 || order > PMM_MAX_ORDER
      || head->seg_id >= g_segment_count)
    {
      return false;
    }

  const uint64_t count = uint64_t{ 1 } << order;
  const physseg &seg = g_physsegs[head->seg_id];
  if (head < seg.pages
      || static_cast<uint64_t> (head - seg.pages)
             >= seg.end_pfn.value () - seg.start_pfn.value ())
    {
      return false;
    }

  const uint64_t pfn = page_to_pfn (head).value ();
  if ((pfn & (count - 1)) != 0 || count > seg.end_pfn.value () - pfn
      || head->buddy_order != order
      || (head->buddy_flags & ~buddy_page_flags::KERNEL_RAW)
             != buddy_page_flags::COMPOUND_HEAD
      || head->owner.uobject != nullptr)
    {
      return false;
    }

  for (uint64_t i = 0; i < count; ++i)
    {
      const vm_page &pg = head[i];
      if (!uvm_page_can_free_single (&pg) || pg.seg_id != head->seg_id
          || pg.domain_id != head->domain_id)
        {
          return false;
        }

      if (i != 0
          && (pg.buddy_flags != buddy_page_flags::COMPOUND_TAIL
              || pg.buddy_order != 0 || pg.owner.compound_head != head))
        {
          return false;
        }
    }

  return true;
}

lx::result<vm_page *>
pmm_alloc_pages (uint8_t order, alloc_flags flags, bool raw,
                 uint8_t domain_id) noexcept
{
  LX_ASSERT (!in_hard_irq ());
  if (order > PMM_MAX_ORDER || domain_id >= MAX_NUMA_DOMAINS
      || ((flags & alloc_flags::SLEEP) != alloc_flags::NONE
          && (flags & alloc_flags::NOSLEEP) != alloc_flags::NONE))
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  const bool sleep = (flags & alloc_flags::SLEEP) != alloc_flags::NONE;
  LX_ASSERT (!sleep || can_sleep ());
  while (true)
    {
      const uint64_t epoch = g_free_epoch.load (ktl::memory_order_seq_cst);

      // Remember the epoch before scanning: a free during this failed scan
      // must cause a retry after the sleeper has published its presence.
      for (size_t n = 0; n < MAX_NUMA_DOMAINS; ++n)
        {
          pmm_domain &dom = g_pmm_domains[(domain_id + n) % MAX_NUMA_DOMAINS];
          if (vm_page *head = try_alloc (dom, order, raw); head != nullptr)
            {
              if ((flags & alloc_flags::ZERO) != alloc_flags::NONE)
                {
                  memset (phys_to_virt (page_to_paddr (head)), 0,
                          PAGE_SIZE * (size_t{ 1 } << order));
                }

              return lx::ok (head);
            }
        }

      if (!sleep)
        {
          return lx::error (LX_ERR_NO_MEMORY);
        }

      pmm_domain &dom = g_pmm_domains[domain_id];
      dom.lock.acquire ();

      // Dekker handshake with free: publish this sleeper before rechecking
      // the epoch. In the SC order, either we observe the free or the freer
      // observes a waiter. Both sides cannot miss each other's publication.
      ++dom.waiter_count;
      g_total_waiters.fetch_add (1, ktl::memory_order_seq_cst);
      if (g_free_epoch.load (ktl::memory_order_seq_cst) != epoch)
        {
          --dom.waiter_count;
          g_total_waiters.fetch_sub (1, ktl::memory_order_seq_cst);
          dom.lock.release ();
          continue;
        }

      // Queue publication precedes the hook's atomic unlock-and-sleep.
      // It returns with the PMM lock released; retry allocation after wake.
      pmm_wait_for_pages_unlock (&dom);
      dom.lock.acquire ();
      --dom.waiter_count;
      g_total_waiters.fetch_sub (1, ktl::memory_order_seq_cst);
      dom.lock.release ();
    }
}

void
pmm_free_pages (vm_page *head, uint8_t order) noexcept
{
  LX_ASSERT (!in_hard_irq () && head != nullptr && order <= PMM_MAX_ORDER
             && head->domain_id < MAX_NUMA_DOMAINS);
  pmm_domain &dom = g_pmm_domains[head->domain_id];
  {
    kbl::auto_lock guard (&dom.lock);
    if (order == 0)
      {
        LX_ASSERT (uvm_page_can_free_single (head)
                   && head->owner.uobject == nullptr && head->buddy_order == 0
                   && (head->buddy_flags & ~buddy_page_flags::KERNEL_RAW)
                          == buddy_page_flags::NONE);
      }
    else
      {
        LX_ASSERT (uvm_pages_can_free_block (head, order));
      }

    for (uint64_t i = 0; i < (uint64_t{ 1 } << order); ++i)
      {
        head[i].pqflags = page_qflags::NONE;
        head[i].buddy_flags = buddy_page_flags::NONE;
        head[i].owner.uobject = nullptr;
        head[i].slab_meta = 0;
      }

    vm_page *block = head;
    uint8_t current_order = order;
    const physseg &seg = g_physsegs[head->seg_id];

    // XOR finds the physical buddy, but a merge must stay in this segment
    // and NUMA domain. Remove its list entry before rewriting tail metadata.
    while (current_order < PMM_MAX_ORDER)
      {
        const uint64_t pfn = page_to_pfn (block).value ();
        const uint64_t other = pfn ^ (uint64_t{ 1 } << current_order);
        if (other < seg.start_pfn.value () || other >= seg.end_pfn.value ())
          {
            break;
          }

        vm_page *buddy = seg.pages + (other - seg.start_pfn.value ());
        if (buddy->domain_id != head->domain_id
            || buddy->seg_id != head->seg_id || buddy->buddy_flags != FREE_HEAD
            || buddy->buddy_order != current_order)
          {
            break;
          }

        pmm_remove_free_locked (dom, buddy, current_order);
        block = ktl::min (block, buddy);
        ++current_order;
      }

    pmm_push_free_locked (dom, block, current_order);
    dom.free_pages += uint64_t{ 1 } << order;
    g_free_epoch.fetch_add (1, ktl::memory_order_seq_cst);
  }

  // Pair with waiter publication above. The common case stops here without
  // taking another domain lock. A registered sleeper can use any NUMA domain.
  if (g_total_waiters.load (ktl::memory_order_seq_cst) == 0)
    {
      return;
    }

  // A caller sleeping on its preferred domain can use RAM from any domain.
  for (pmm_domain &target : g_pmm_domains)
    {
      bool wake = false;
      {
        kbl::auto_lock guard (&target.lock);
        wake = target.waiter_count != 0;
      }

      if (wake)
        {
          pmm_wake_page_waiters (&target);
        }
    }
}

pmm_stats
pmm_get_stats (uint8_t domain_id) noexcept
{
  LX_ASSERT (!in_hard_irq () && domain_id < MAX_NUMA_DOMAINS);
  pmm_domain &domain = g_pmm_domains[domain_id];
  kbl::auto_lock guard (&domain.lock);
  return { domain.total_pages, domain.free_pages, domain.non_empty_mask,
           domain.waiter_count };
}

// ---- Scheduler wait-queue integration ----

LX_WEAK void
pmm_wait_for_pages_unlock (pmm_domain *dom) noexcept
{
  dom->lock.release ();
  LX_PANIC ("PMM SLEEP requires wait_queue integration");
}

LX_WEAK void
pmm_wake_page_waiters (pmm_domain *) noexcept
{
}
