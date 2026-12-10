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

// UVM page ownership, independent Buddy state, and inline reverse mappings.

#ifndef UVM_PAGE_H
#define UVM_PAGE_H

#include <uvm/types.h>

#include <kbl/intrusive_double_list.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lume/spin_lock.h>

struct uvm_object;
struct vm_anon;
class pmap;

// ---- Flags grouped by their owning lock ----

// Protected by the MI owner's lock. Identity/owner transitions also hold the
// page interlock (Level 4c); PMM clears these only after exclusive teardown.
enum class LX_FLAG_ENUM page_flags : uint32_t
{
  NONE = 0,
  ANON = 1u << 0,
  AOBJ = 1u << 1,
  FILE = 1u << 2,
  TABLED = 1u << 3,
  BUSY = 1u << 4,
  CLEAN = 1u << 5,
  DIRTY = 1u << 6,
  FAKE = 1u << 7,
  RDONLY = 1u << 8,
  RELEASED = 1u << 9,
};
KBL_ENABLE_ENUM_BITS (page_flags)

// Protected by the page interlock (4c). LRU changes additionally take the
// page-queue lock (4d). RELEASING seals a detached page for PMM handoff.
enum class LX_FLAG_ENUM page_qflags : uint32_t
{
  NONE = 0,
  WANTED = 1u << 0,
  WIRED = 1u << 1,
  ACTIVE = 1u << 2,
  INACTIVE = 1u << 3,
  RELEASING = 1u << 4,
  EXEC_SYNCED = 1u << 5,
};
KBL_ENABLE_ENUM_BITS (page_qflags)

// Protected solely by the PMM domain lock (4b2). Allocated compound metadata
// remains stable until the caller returns the entire block to PMM.
enum class LX_FLAG_ENUM buddy_page_flags : uint8_t
{
  NONE = 0,
  FREE = 1u << 0,
  BUDDY_HEAD = 1u << 1,
  BUDDY_TAIL = 1u << 2,
  COMPOUND_HEAD = 1u << 3,
  COMPOUND_TAIL = 1u << 4,
  KERNEL_RAW = 1u << 5,
};
KBL_ENABLE_ENUM_BITS (buddy_page_flags)

// ---- MD reverse mapping (PV bucket lock, Level 4a2) ----

// One physical-to-virtual mapping. pv_pmap is non-owning and must be promoted
// to a strong reference under the PV lock before use outside that lock.
struct pv_entry
{
  pmap *pv_pmap = nullptr;
  vaddr_t pv_va{ 0 };
  pv_entry *pv_next = nullptr;
};

static_assert (sizeof (pv_entry) == 24);

// Inline first PV plus accumulated MD attributes and list generation.
// A null mdpg_first.pv_pmap denotes an empty reverse-mapping list.
struct vm_page_md
{
  pv_entry mdpg_first{};
  uint32_t mdpg_attrs = 0;
  uint32_t mdpg_pv_gen = 0;
};

static_assert (sizeof (vm_page_md) == 32 && sizeof (vm_page_md) <= 40);

// Caller holds the PV bucket lock; returns its add/remove generation.
[[nodiscard]] inline uint32_t
vm_pagemd_pvlist_gen (const vm_page_md &md) noexcept
{
  return md.mdpg_pv_gen;
}

// Descriptor for one RAM frame. Ownership separates MI, MD, and Buddy locks;
// the interlock (4c) is never nested with a PMM domain lock (4b2).
struct alignas (64) vm_page
{

  // Hot line: queue membership belongs to PMM while FREE, otherwise to LRU.
  kbl::doubly_linked_list_node_state<vm_page *> queue_node;

  // MI owner lock protects uobject/uanon; 4b2 protects compound_head in free
  // blocks. Allocated tails retain their compound_head until block release.
  union
  {
    uvm_object *uobject;
    vm_anon *uanon;
    vm_page *compound_head;
  } owner{ nullptr };

  uint64_t page_offset = 0;
  page_flags flags = page_flags::NONE;
  page_qflags pqflags = page_qflags::NONE;
  uint32_t wire_count = 0;
  ktl::atomic<uint32_t> pin_count{ 0 };

  // Boot-published identity, followed by 4b2-only Buddy state.
  uint8_t seg_id = 0;
  uint8_t domain_id = 0;
  uint8_t buddy_order = 0;
  buddy_page_flags buddy_flags = buddy_page_flags::NONE;

  // I-cache write generation is protected by interlock (4c).
  uint32_t exec_write_gen = 0;
  spin_lock interlock;

  // Cold line: PV lock protects mdpage. Slab metadata is stable for the
  // lifetime of an allocated backing block, then cleared on PMM release.
  vm_page_md mdpage{};
  uintptr_t slab_meta = 0;
  ktl::array<uint64_t, 3> reserved_cold{};
};

static_assert (sizeof (vm_page) == 128 && offsetof (vm_page, mdpage) == 64);

// Intrusive queue adapter shared by PMM and the future UVM page queues.
struct vm_page_queue_traits
{

  // Caller holds the lock owning this page's current queue membership.
  [[nodiscard]] static kbl::doubly_linked_list_node_state<vm_page *> &
  node_state (vm_page &pg) noexcept
  {
    return pg.queue_node;
  }
};

using vm_page_queue
    = kbl::doubly_linked_list<vm_page *, kbl::default_object_tag,
                              kbl::size_order::N, vm_page_queue_traits>;

// Tests the common release invariants after exclusive owner/LRU/PV teardown.
// This checks one page; order-zero Buddy eligibility is checked separately.
[[nodiscard]] inline bool
uvm_page_can_free_single (const vm_page *pg) noexcept
{
  return pg != nullptr && pg->flags == page_flags::NONE
         && (pg->pqflags == page_qflags::NONE
             || pg->pqflags == page_qflags::RELEASING)
         && pg->wire_count == 0
         && pg->pin_count.load (ktl::memory_order_acquire) == 0
         && pg->mdpage.mdpg_first.pv_pmap == nullptr
         && !pg->queue_node.in_container ();
}

// Tests alignment, ownership, and every head/tail page of an allocated block.
// Caller exclusively owns the block; returns false for invalid metadata.
[[nodiscard]] bool uvm_pages_can_free_block (const vm_page *head,
                                             uint8_t order) noexcept;

#endif // UVM_PAGE_H
