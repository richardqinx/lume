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

// Boot-only physical segment registry and NUMA multi-order Buddy allocator.

#ifndef UVM_PMM_H
#define UVM_PMM_H

#include <uvm/page.h>

#include <kbl/lazy_init.h>
#include <lume/result.h>

// ---- Immutable physical identity ----

// One disjoint half-open RAM interval and its contiguous descriptor array.
// Boot insertion may renumber seg_id; the published registry is immutable
// once concurrent allocation starts. Non-RAM addresses have no descriptor.
struct physseg
{
  pfn_t start_pfn{ 0 };
  pfn_t end_pfn{ 0 };
  vm_page *pages = nullptr;
  uint8_t seg_id = 0;
  uint8_t domain_id = 0;
};

// Per-NUMA Buddy state. Lock 4b2 is below slab locks (4b1) and is never
// nested with vm_page::interlock (4c). PMM has no heap/cache dependency.
struct alignas (CACHE_LINE_SIZE) pmm_domain
{
  spin_lock lock;

  // Every list mutation uses the PMM helpers so its summary bit agrees.
  // Explicit construction during reset avoids static list destructors.
  ktl::array<kbl::lazy_init<vm_page_queue, kbl::lazy_init_check::NONE>,
             PMM_NUM_ORDERS>
      free_lists TA_GUARDED (lock);
  uint32_t non_empty_mask TA_GUARDED (lock) = 0;

  // total_pages is boot-published. Free and waiter counts require lock.
  uint64_t total_pages = 0;
  uint64_t free_pages TA_GUARDED (lock) = 0;
  uint32_t waiter_count TA_GUARDED (lock) = 0;
};

// Consistent snapshot captured under one domain's 4b2 lock.
struct pmm_stats
{
  uint64_t total_pages = 0;
  uint64_t free_pages = 0;
  uint32_t non_empty_mask = 0;
  uint32_t waiter_count = 0;
};

extern ktl::array<physseg, MAX_PHYSSEGS> g_physsegs;
extern ktl::array<pmm_domain, MAX_NUMA_DOMAINS> g_pmm_domains;

// Lockless O(1) conversions, valid in all contexts for a registered page.
[[nodiscard]] pfn_t page_to_pfn (const vm_page *pg) noexcept;
[[nodiscard]] paddr_t page_to_paddr (const vm_page *pg) noexcept;

// Lockless O(log N) lookups; return nullptr for MMIO and unregistered RAM.
// paddr_to_page accepts an address anywhere within a registered page.
[[nodiscard]] vm_page *pfn_to_page (pfn_t pfn) noexcept;
[[nodiscard]] vm_page *paddr_to_page (paddr_t pa) noexcept;

// Returns the boot-published segment count; safe in all contexts.
[[nodiscard]] uint32_t pmm_physseg_count () noexcept;

// ---- Allocation and release ----

// Single-CPU boot/host reset with no active allocations or sleepers. The old
// descriptor arrays must remain alive until their free lists are detached.
void pmm_reset_for_boot () noexcept;

// Registers initialized descriptors for [start, end) during single-CPU boot.
// Returns INVALID_ARGS, ALREADY_EXISTS, or NO_RESOURCES without publication
// on failure. Requires reset first and valid, disjoint descriptor storage.
[[nodiscard]] lx_status_t pmm_register_region (pfn_t start, pfn_t end,
                                               vm_page *pages,
                                               uint8_t domain_id = 0) noexcept;

// Allocates 2^order contiguous pages, preferring domain_id then falling back
// to all domains. Requires !in_hard_irq (); SLEEP also requires can_sleep ().
// Returns INVALID_ARGS for invalid order/domain/flag combinations, otherwise
// NO_MEMORY on nonblocking exhaustion. ZERO runs outside the domain lock.
[[nodiscard]] lx::result<vm_page *>
pmm_alloc_pages (uint8_t order, alloc_flags flags, bool kernel_raw = false,
                 uint8_t domain_id = 0) noexcept;

// Order-zero convenience entry; uses the same context and error contract.
[[nodiscard]] inline lx::result<vm_page *>
pmm_alloc_page (alloc_flags flags, bool kernel_raw = false,
                uint8_t domain_id = 0) noexcept
{
  return pmm_alloc_pages (0, flags, kernel_raw, domain_id);
}

// Requires !in_hard_irq () and exclusive ownership after MI/PV teardown.
// Validates the entire allocation, asserts broken invariants, and coalesces
// only within the same segment and domain. No 4c lock may be held.
void pmm_free_pages (vm_page *head, uint8_t order) noexcept;

// Order-zero release; compound heads/tails are rejected by invariant checks.
inline void
pmm_free_page (vm_page *pg) noexcept
{
  pmm_free_pages (pg, 0);
}

// Requires !in_hard_irq () and a valid domain; returns its locked snapshot.
[[nodiscard]] pmm_stats pmm_get_stats (uint8_t domain_id) noexcept;

// Wait hook: called with ONLY dom->lock held. Enqueue under the wait lock
// before releasing dom->lock, then sleep and return with dom->lock released.
// The weak default panics until the scheduler wait_queue backend is linked.
void pmm_wait_for_pages_unlock (pmm_domain *dom) noexcept TA_REL (dom->lock);

// Wake hook: called without a PMM lock, after a free with registered waiters.
void pmm_wake_page_waiters (pmm_domain *dom) noexcept;

// ---- Single-CPU boot memory planning ----

// Half-open byte interval. domain_id applies only to affinity/planned ranges.
struct pmm_memory_range
{
  uintptr_t start = 0;
  uintptr_t end = 0;
  uint8_t domain_id = 0;
};

// Allocation-free RAM/reservation/NUMA collector. The caller keeps it in
// boot storage and supplies an established direct map before finalization.
class pmm_boot_map
{
public:
  static constexpr size_t MAX_RANGES = 256;

  // Append a firmware RAM range or exclusion. Boot-only; reject zero length,
  // overflow, finalized maps, or exhausted fixed-capacity storage.
  [[nodiscard]] lx_status_t add_ram (paddr_t start, size_t length) noexcept;
  [[nodiscard]] lx_status_t reserve (paddr_t start, size_t length) noexcept;

  // Attach a NUMA domain to a byte range; conflicting overlaps are rejected
  // by finalization. Uses the same boot context and append error contract.
  [[nodiscard]] lx_status_t add_affinity (paddr_t start, size_t length,
                                          uint8_t domain_id) noexcept;

  // Maps a firmware proximity ID to a dense domain ID, or NO_RESOURCES.
  // Boot-only; the result remains stable throughout this map's lifetime.
  [[nodiscard]] lx::result<uint8_t> domain_for (uint32_t proximity) noexcept;

  // Normalize RAM, subtract reservations, split domains, and carve metadata
  // for the maximum usable page count in each range. Boot-only, before any
  // PMM registration. Returns planning/registration errors to the caller;
  // successful registration is one-shot. A registration failure is fatal
  // to that boot attempt and may leave earlier segments registered.
  [[nodiscard]] lx_status_t finalize_and_register () noexcept;

private:
  lx_status_t add (ktl::array<pmm_memory_range, MAX_RANGES> &ranges,
                   size_t &count, paddr_t start, size_t length,
                   uint8_t domain_id) noexcept;

  // Byte ranges are collected before any allocator or locks are available.
  ktl::array<pmm_memory_range, MAX_RANGES> m_ram{};
  ktl::array<pmm_memory_range, MAX_RANGES> m_reserved{};
  ktl::array<pmm_memory_range, MAX_RANGES> m_affinity{};
  size_t m_ram_count = 0;
  size_t m_reserved_count = 0;
  size_t m_affinity_count = 0;

  // Boot-local proximity mapping and one-shot publication state.
  ktl::array<uint32_t, MAX_NUMA_DOMAINS> m_proximity{};
  size_t m_domain_count = 0;
  bool m_finalized = false;
};

#endif // UVM_PMM_H
