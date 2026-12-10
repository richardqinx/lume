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

// Per-CPU magazines, shared depots, and page-backed slabs (lock level 4b1).

#include <lume/pool_cache.h>

#include <string.h>

#include <uvm/physmap.h>
#include <kbl/auto_lock.h>
#include <ktl/algorithm.h>
#include <ktl/bit.h>
#include <ktl/new.h>

// Intrusive registry adapter; the registry lock owns membership changes.
struct pool_registry_traits
{
  [[nodiscard]] static kbl::doubly_linked_list_node_state<pool_cache *> &
  node_state (pool_cache &cache) noexcept
  {
    return cache.m_registry_node.get ();
  }
};

namespace
{

// ---- Nonrecursive bootstrap caches and permanent registry ----

using registry
    = kbl::doubly_linked_list<pool_cache *, kbl::default_object_tag,
                              kbl::size_order::N, pool_registry_traits>;

// Level 4b1 registry membership; callbacks execute after releasing its lock.
constinit kbl::lazy_init<registry, kbl::lazy_init_check::NONE> g_pool_registry;
constinit spin_lock g_registry_lock;
constinit pool_cache g_slab_header_cache;
constinit pool_cache g_magazine_cache;

// Written during single-CPU bootstrap and immutable after publication.
constinit bool g_bootstrapped = false;
constinit bool g_registry_ready = false;
slab_magazine *
new_magazine () noexcept
{
  lx::result<void *> storage = g_magazine_cache.alloc (alloc_flags::NOSLEEP);
  if (storage.is_error ())
    {
      return nullptr;
    }

  return ::new (storage.value ()) slab_magazine{};
}

} // namespace

// ---- Cache publication and backend slot ownership ----

lx_status_t
pool_cache::init (ktl::string_view name, size_t obj_size, size_t align,
                  pool_flags flags, pool_ctor_fn ctor,
                  pool_dtor_fn dtor) noexcept
{
  LX_ASSERT (!in_hard_irq ());
  if (m_initialized)
    {
      return LX_ERR_BAD_STATE;
    }

  if (this != &g_slab_header_cache && this != &g_magazine_cache
      && !g_bootstrapped)
    {
      return LX_ERR_BAD_STATE;
    }

  if (obj_size == 0 || obj_size > PAGE_SIZE || !ktl::has_single_bit (align)
      || align > PAGE_SIZE || name.empty ())
    {
      return LX_ERR_INVALID_ARGS;
    }

  if ((flags & pool_flags::ON_SLAB_HEADER) != pool_flags::NONE
      && (flags & pool_flags::NO_MAGAZINE) == pool_flags::NONE)
    {
      return LX_ERR_INVALID_ARGS;
    }
  m_name = name;
  m_obj_size = obj_size;
  m_align = ktl::max (align, alignof (void *));
  m_slot_stride
      = (ktl::max (obj_size, sizeof (void *)) + m_align - 1) & ~(m_align - 1);
  m_flags = flags;
  m_ctor = ctor;
  m_dtor = dtor;

  // Select backing Buddy order so every cache holds multiple slots without
  // exceeding the 512-bit free_bitmap (<= 512B -> 4 KiB, <= 1024B -> 8 KiB,
  // <= 4096B -> 16 KiB). On-slab bootstrap headers stay single-page.
  if (has (pool_flags::ON_SLAB_HEADER))
    {
      m_slab_order = 0;
      const size_t header_bytes
          = (sizeof (slab_header) + m_align - 1) & ~(m_align - 1);
      if (header_bytes + m_slot_stride > PAGE_SIZE)
        {
          return LX_ERR_INVALID_ARGS;
        }
    }
  else if (m_slot_stride <= 512)
    {
      m_slab_order = 0;
    }
  else if (m_slot_stride <= 1024)
    {
      m_slab_order = 1;
    }
  else
    {
      m_slab_order = 2;
    }

  {
    kbl::auto_lock guard (&m_slab_lock);
    m_partial_slabs.initialize ();
    m_full_slabs.initialize ();
    m_empty_slabs.initialize ();
  }

  {
    kbl::auto_lock guard (&m_depot_lock);
    m_full_mags.initialize ();
    m_empty_mags.initialize ();
  }

  m_registry_node.initialize ();

  {
    kbl::auto_lock guard (&g_registry_lock);
    if (!g_registry_ready)
      {
        g_pool_registry.initialize ();
        g_registry_ready = true;
      }

    g_pool_registry->push_back (this);
    m_initialized = true;
  }

  return LX_OK;
}

pool_cache::slab_list &
pool_cache::list_for (slab_header *slab) noexcept
{
  switch (slab->list)
    {
    case slab_header::membership::EMPTY:
      return *m_empty_slabs;
    case slab_header::membership::PARTIAL:
      return *m_partial_slabs;
    case slab_header::membership::FULL:
      return *m_full_slabs;
    }

  LX_PANIC ("invalid slab list");
}

void
pool_cache::reclassify (slab_header *slab) noexcept
{
  list_for (slab).erase (*slab);
  slab->list = slab->in_use == 0 ? slab_header::membership::EMPTY
                                 : (slab->in_use == slab->total_objs
                                        ? slab_header::membership::FULL
                                        : slab_header::membership::PARTIAL);
  list_for (slab).push_front (slab);
}

void *
pool_cache::take_existing_locked () noexcept
{
  slab_header *slab = nullptr;
  if (!m_partial_slabs->is_empty ())
    {
      slab = &m_partial_slabs->front ();
    }
  else if (!m_empty_slabs->is_empty ())
    {
      slab = &m_empty_slabs->front ();
    }
  else
    {
      return nullptr;
    }

  LX_ASSERT (slab->non_empty_words != 0);
  const size_t word = ktl::countr_zero (slab->non_empty_words);
  const size_t bit_index = ktl::countr_zero (slab->free_bitmap[word]);
  const size_t index = word * 64 + bit_index;
  LX_ASSERT (index < slab->total_objs);

  slab->free_bitmap[word] &= ~(uint64_t{ 1 } << bit_index);
  if (slab->free_bitmap[word] == 0)
    {
      slab->non_empty_words &= static_cast<uint8_t> (~(1u << word));
    }

  void *obj = static_cast<uint8_t *> (slab->slots) + index * m_slot_stride;

  // A cached or in-transit slot is still handed out from this bitmap.
  ++slab->in_use;
  ++m_stats.in_use;
  reclassify (slab);
  return obj;
}

void *
pool_cache::take_existing () noexcept
{
  kbl::auto_lock guard (&m_slab_lock);
  return take_existing_locked ();
}

size_t
pool_cache::take_existing_batch (void **out, size_t max_count) noexcept
{
  kbl::auto_lock guard (&m_slab_lock);
  size_t taken = 0;
  while (taken < max_count)
    {
      void *slot = take_existing_locked ();
      if (slot == nullptr)
        {
          break;
        }
      out[taken++] = slot;
    }

  return taken;
}

lx::result<void *>
pool_cache::grow (alloc_flags flags) noexcept
{

  // The frontend has released its Level 4b1 lock AND exited preempt_guard.
  // Both header allocation and pmm_alloc_pages may therefore honor SLEEP.
  slab_header *slab = nullptr;
  if (!has (pool_flags::ON_SLAB_HEADER))
    {
      lx::result<void *> storage = g_slab_header_cache.alloc (flags);
      if (storage.is_error ())
        {
          return storage.take_error ();
        }
      slab = ::new (storage.value ()) slab_header{};
    }

  // Prefer the current CPU's NUMA domain; PMM falls back across all domains.
  uint8_t domain_id = 0;
  {
    preempt_guard preempt;
    domain_id = cur_cpu ()->numa_domain_id;
  }

  lx::result<vm_page *> pages
      = pmm_alloc_pages (m_slab_order, flags, true, domain_id);
  if (pages.is_error ())
    {
      if (slab != nullptr)
        {
          slab->~slab_header ();
          g_slab_header_cache.free (slab);
        }

      return pages.take_error ();
    }

  vm_page *head = pages.value ();
  uint8_t *start
      = static_cast<uint8_t *> (phys_to_virt (page_to_paddr (head)));
  const size_t slab_bytes = PAGE_SIZE << m_slab_order;
  size_t offset = 0;
  if (has (pool_flags::ON_SLAB_HEADER))
    {
      slab = ::new (static_cast<void *> (start)) slab_header{};
      offset = (sizeof (slab_header) + m_align - 1) & ~(m_align - 1);
    }

  LX_ASSERT (slab != nullptr);
  slab->owner_cache = this;
  slab->head_page = head;
  slab->slots = start + offset;
  slab->total_objs
      = static_cast<uint32_t> ((slab_bytes - offset) / m_slot_stride);
  LX_ASSERT (slab->total_objs != 0
             && slab->total_objs <= slab->free_bitmap.size () * 64);

  for (uint32_t i = 0; i < slab->total_objs; ++i)
    {
      void *obj = start + offset + i * m_slot_stride;
      if (m_ctor != nullptr)
        {
          m_ctor (obj);
        }

      if (i != 0)
        {
          const size_t word = i / 64;
          slab->free_bitmap[word] |= uint64_t{ 1 } << (i % 64);
          slab->non_empty_words |= static_cast<uint8_t> (1u << word);
        }
    }

  // Slot zero is in transit to this caller, so it is never backend-free.
  slab->in_use = 1;
  head->slab_meta = reinterpret_cast<uintptr_t> (slab);

  {
    kbl::auto_lock guard (&m_slab_lock);
    slab->list = slab->in_use == slab->total_objs
                     ? slab_header::membership::FULL
                     : slab_header::membership::PARTIAL;
    list_for (slab).push_front (slab);
    ++m_stats.slabs;
    m_stats.total_objects += slab->total_objs;
    ++m_stats.in_use;
  }

  return lx::ok (static_cast<void *> (start + offset));
}

slab_header *
pool_cache::find_slab (void *obj) const noexcept
{
  vm_page *page = paddr_to_page (virt_to_phys (obj));
  LX_ASSERT (page != nullptr);
  if ((page->buddy_flags & buddy_page_flags::COMPOUND_TAIL)
      != buddy_page_flags::NONE)
    {
      page = page->owner.compound_head;
    }

  slab_header *slab = reinterpret_cast<slab_header *> (page->slab_meta);
  LX_ASSERT (slab != nullptr && slab->owner_cache == this);
  return slab;
}

void
pool_cache::return_slot_locked (slab_header *slab, void *obj) noexcept
{
  const uintptr_t address = reinterpret_cast<uintptr_t> (obj);
  const uintptr_t base = reinterpret_cast<uintptr_t> (slab->slots);
  LX_ASSERT (address >= base && (address - base) % m_slot_stride == 0);

  const size_t index = (address - base) / m_slot_stride;
  LX_ASSERT (index < slab->total_objs && slab->in_use > 0);

  const size_t word = index / 64;
  const uint64_t bit = uint64_t{ 1 } << (index % 64);

  // A backend-free bit already set here is an immediate double free.
  LX_ASSERT ((slab->free_bitmap[word] & bit) == 0);
  slab->free_bitmap[word] |= bit;
  slab->non_empty_words |= static_cast<uint8_t> (1u << word);

  // Only a real return to the backend can make the slab reclaimable.
  --slab->in_use;
  --m_stats.in_use;
  reclassify (slab);
}

void
pool_cache::return_slot (void *obj) noexcept
{
  slab_header *slab = find_slab (obj);
  kbl::auto_lock guard (&m_slab_lock);
  return_slot_locked (slab, obj);
}

// ---- CPU-private magazines and shared depot transfers ----

void
pool_cache::return_magazine (slab_magazine *mag) noexcept
{
  if (mag == nullptr)
    {
      return;
    }

  kbl::auto_lock guard (&m_depot_lock);
  if (mag->count == 0)
    {
      m_empty_mags->push_front (mag);
    }
  else
    {
      m_full_mags->push_front (mag);
    }
}

void
pool_cache::release_magazine (slab_magazine *mag) noexcept
{
  if (mag->count != 0)
    {
      // Batch every slot return under a single Level 4b1 slab lock; find_slab
      // is lockless and reads only immutable segment and backing-page state.
      kbl::auto_lock guard (&m_slab_lock);
      while (mag->count != 0)
        {
          void *obj = mag->objs[--mag->count];
          return_slot_locked (find_slab (obj), obj);
        }
    }

  mag->~slab_magazine ();
  g_magazine_cache.free (mag);
}

void *
pool_cache::magazine_alloc () noexcept
{
  preempt_guard preempt;
  per_cpu_pool_cache &cpu = m_cpus[cur_cpu ()->cpu_id];
  if (cpu.loaded == nullptr || cpu.loaded->count == 0)
    {
      if (cpu.prev != nullptr && cpu.prev->count != 0)
        {
          ktl::swap (cpu.loaded, cpu.prev);
        }
      else
        {
          kbl::auto_lock guard (&m_depot_lock);
          if (!m_full_mags->is_empty ())
            {
              if (cpu.loaded != nullptr)
                {
                  m_empty_mags->push_front (cpu.loaded);
                }
              cpu.loaded = m_full_mags->pop_front ();
            }
        }
    }

  if (cpu.loaded == nullptr || cpu.loaded->count == 0)
    {
      return nullptr;
    }

  return cpu.loaded->objs[--cpu.loaded->count];
}

lx::result<void *>
pool_cache::alloc (alloc_flags flags) noexcept
{
  LX_ASSERT (m_initialized && !in_hard_irq ());
  LX_ASSERT ((flags & alloc_flags::SLEEP) == alloc_flags::NONE
             || can_sleep ());
  if ((flags & alloc_flags::SLEEP) != alloc_flags::NONE
      && (flags & alloc_flags::NOSLEEP) != alloc_flags::NONE)
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  if (m_ctor != nullptr && (flags & alloc_flags::ZERO) != alloc_flags::NONE)
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  void *object = nullptr;
  if (!has (pool_flags::NO_MAGAZINE))
    {
      object = magazine_alloc ();
      if (object == nullptr)
        {

          // Empty existing magazines can be refilled in place. Allocate a
          // magazine only when one of this CPU's two pointers is absent.
          bool needs_magazine = false;
          {
            preempt_guard preempt;
            const per_cpu_pool_cache &cpu = m_cpus[cur_cpu ()->cpu_id];
            needs_magazine = cpu.loaded == nullptr || cpu.prev == nullptr;
          }

          slab_magazine *fresh = needs_magazine ? new_magazine () : nullptr;
          {

            // Re-read the CPU after leaving preemption exclusion above.
            // The newly acquired magazine may be unnecessary after migration.
            preempt_guard preempt;
            per_cpu_pool_cache &cpu = m_cpus[cur_cpu ()->cpu_id];
            if (cpu.loaded == nullptr)
              {
                cpu.loaded = fresh;
                fresh = nullptr;
              }
            else if (cpu.prev == nullptr)
              {
                cpu.prev = fresh;
                fresh = nullptr;
              }

            // Refill the empty loaded magazine under a single 4b1 slab lock.
            if (cpu.loaded != nullptr && cpu.loaded->count == 0)
              {
                cpu.loaded->count
                    = static_cast<uint32_t> (take_existing_batch (
                        cpu.loaded->objs.data (), SLAB_MAGAZINE_CAPACITY));
                if (cpu.loaded->count != 0)
                  {
                    object = cpu.loaded->objs[--cpu.loaded->count];
                  }
              }
          }

          if (fresh != nullptr)
            {
              fresh->~slab_magazine ();
              g_magazine_cache.free (fresh);
            }
        }
    }

  if (object == nullptr)
    {
      object = take_existing ();
    }

  // All frontend guards have ended. A blocking grow never spans a CPU-local
  // reference or either 4b1 lock; return its first slot directly to the
  // caller.
  if (object == nullptr)
    {
      lx::result<void *> result = grow (flags);
      if (result.is_error ())
        {
          return result.take_error ();
        }
      object = result.value ();
    }

  if ((flags & alloc_flags::ZERO) != alloc_flags::NONE)
    {
      memset (object, 0, m_obj_size);
    }

  m_allocations.fetch_add (1, ktl::memory_order_relaxed);
  return lx::ok (object);
}

void
pool_cache::free (void *obj) noexcept
{
  LX_ASSERT (m_initialized && obj != nullptr && !in_hard_irq ());
  m_frees.fetch_add (1, ktl::memory_order_relaxed);
  if (!has (pool_flags::NO_MAGAZINE))
    {
      preempt_guard preempt;
      per_cpu_pool_cache &cpu = m_cpus[cur_cpu ()->cpu_id];
      if ((cpu.loaded == nullptr
           || cpu.loaded->count == SLAB_MAGAZINE_CAPACITY)
          && cpu.prev != nullptr && cpu.prev->count < SLAB_MAGAZINE_CAPACITY)
        {
          ktl::swap (cpu.loaded, cpu.prev);
        }

      if (cpu.loaded != nullptr && cpu.loaded->count < SLAB_MAGAZINE_CAPACITY)
        {
          cpu.loaded->objs[cpu.loaded->count++] = obj;
          return;
        }

      // Both per-CPU magazines are full or absent; exchange with the depot.
      {
        kbl::auto_lock guard (&m_depot_lock);
        if (!m_empty_mags->is_empty ())
          {
            slab_magazine *empty = m_empty_mags->pop_front ();
            if (cpu.prev == nullptr)
              {
                cpu.prev = cpu.loaded;
              }
            else if (cpu.loaded != nullptr)
              {
                m_full_mags->push_front (cpu.loaded);
              }

            cpu.loaded = empty;
            cpu.loaded->objs[cpu.loaded->count++] = obj;
            return;
          }
        else if (cpu.loaded != nullptr)
          {
            m_full_mags->push_front (cpu.loaded);
            cpu.loaded = nullptr;
          }
      }
    }

  return_slot (obj);
}

// ---- CPU offline, pressure reclaim, and snapshots ----

void
pool_cache::drain_cpu (cpu_id_t id) noexcept
{
  LX_ASSERT (m_initialized && id < MAX_CPUS);
  if (has (pool_flags::NO_MAGAZINE))
    {
      return;
    }
  preempt_guard preempt;
  per_cpu_pool_cache &cpu = m_cpus[id];
  slab_magazine *loaded = ktl::exchange (cpu.loaded, nullptr);
  slab_magazine *prev = ktl::exchange (cpu.prev, nullptr);
  return_magazine (loaded);
  return_magazine (prev);
}

void
pool_cache::reclaim_magazines () noexcept
{
  LX_ASSERT (m_initialized && !in_hard_irq ());
  if (has (pool_flags::NO_MAGAZINE))
    {
      return;
    }
  mag_list full;
  mag_list empty;
  {
    kbl::auto_lock guard (&m_depot_lock);
    full.swap (*m_full_mags);
    empty.swap (*m_empty_mags);
  }

  while (!full.is_empty ())
    {
      release_magazine (full.pop_front ());
    }

  while (!empty.is_empty ())
    {
      release_magazine (empty.pop_front ());
    }
}

void
pool_cache::reclaim_empty_slabs () noexcept
{
  LX_ASSERT (m_initialized && can_sleep ());
  slab_list pending;
  {
    kbl::auto_lock guard (&m_slab_lock);
    pending.swap (*m_empty_slabs);
    for (const slab_header &slab : pending)
      {
        --m_stats.slabs;
        m_stats.total_objects -= slab.total_objs;
      }
  }

  if (pending.is_empty ())
    {
      return;
    }

  // Detachment prevents reuse while pre-existing lockless readers finish.
  // No slab/depot lock is held across the single grace period for this batch.
  if (has (pool_flags::TYPE_STABLE))
    {
      synchronize_preempt ();
    }

  while (!pending.is_empty ())
    {
      slab_header *slab = pending.pop_front ();
      vm_page *head = slab->head_page;
      if (m_dtor != nullptr)
        {
          for (uint32_t i = 0; i < slab->total_objs; ++i)
            {
              m_dtor (static_cast<uint8_t *> (slab->slots)
                      + i * m_slot_stride);
            }
        }

      const bool on_slab = has (pool_flags::ON_SLAB_HEADER);
      slab->~slab_header ();
      if (!on_slab)
        {
          g_slab_header_cache.free (slab);
        }

      pmm_free_pages (head, m_slab_order);
    }
}

pool_cache_stats
pool_cache::stats () const noexcept
{
  LX_ASSERT (m_initialized && !in_hard_irq ());
  kbl::auto_lock guard (&m_slab_lock);
  pool_cache_stats snapshot = m_stats;
  snapshot.allocations = m_allocations.load (ktl::memory_order_relaxed);
  snapshot.frees = m_frees.load (ktl::memory_order_relaxed);
  return snapshot;
}

lx_status_t
pool_cache_bootstrap () noexcept
{
  if (g_bootstrapped)
    {
      return LX_OK;
    }

  lx_status_t status = g_slab_header_cache.init (
      "slab-header", sizeof (slab_header), alignof (slab_header),
      pool_flags::NO_MAGAZINE | pool_flags::ON_SLAB_HEADER);
  if (status != LX_OK)
    {
      return status;
    }
  status = g_magazine_cache.init ("magazine", sizeof (slab_magazine),
                                  alignof (slab_magazine),
                                  pool_flags::NO_MAGAZINE);
  if (status != LX_OK)
    {
      return status;
    }
  g_bootstrapped = true;
  return LX_OK;
}

namespace
{

template <class Fn>
void
visit_caches (Fn fn) noexcept
{

  // Caches have permanent lifetime. Advance under the registry lock, then
  // drop it before callbacks that can acquire cache locks or wait for grace.
  g_registry_lock.acquire ();
  if (!g_registry_ready)
    {
      g_registry_lock.release ();
      return;
    }
  auto it = g_pool_registry->begin ();
  while (it != g_pool_registry->end ())
    {
      pool_cache *cache = &*it;
      ++it;
      g_registry_lock.release ();
      fn (*cache);
      g_registry_lock.acquire ();
    }

  g_registry_lock.release ();
}

} // namespace

// ---- Global cache maintenance ----

void
pool_cache_drain_cpu_offline (cpu_id_t cpu) noexcept
{
  visit_caches ([cpu] (pool_cache &cache) { cache.drain_cpu (cpu); });
}

void
pool_cache_reclaim_all () noexcept
{
  if (!g_bootstrapped)
    {
      return;
    }

  visit_caches ([] (pool_cache &cache) { cache.reclaim_magazines (); });
  visit_caches ([] (pool_cache &cache) { cache.reclaim_empty_slabs (); });

  // Frontend headers and magazines have now returned to bootstrap caches.
  g_magazine_cache.reclaim_empty_slabs ();
  g_slab_header_cache.reclaim_empty_slabs ();
}
