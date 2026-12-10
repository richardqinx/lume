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

// Bonwick per-CPU magazines, shared depots, and page-backed object caches.

#ifndef LUME_POOL_CACHE_H
#define LUME_POOL_CACHE_H

#include <uvm/pmm.h>

#include <ktl/string_view.h>

// Cache policy. TYPE_STABLE preserves constructed objects until a grace
// period completes; ON_SLAB_HEADER is the nonrecursive bootstrap layout.
enum class LX_FLAG_ENUM pool_flags : uint32_t
{
  NONE = 0,
  TYPE_STABLE = 1u << 0,
  NO_MAGAZINE = 1u << 1,
  ON_SLAB_HEADER = 1u << 2,
};
KBL_ENABLE_ENUM_BITS (pool_flags)

inline constexpr size_t SLAB_MAGAZINE_CAPACITY = 31;

// An entire magazine moves between CPU-private storage and the 4b1 depot.
// Objects here remain counted in their backing slab's in_use value.
struct slab_magazine : public kbl::doubly_linked_listable<slab_magazine *>
{
  uint32_t count = 0;
  ktl::array<void *, SLAB_MAGAZINE_CAPACITY> objs{};
};

// CPU-private hot state, accessed only with preemption disabled. Remote drain
// is permitted only after the owner CPU has stopped accessing this pair.
struct alignas (CACHE_LINE_SIZE) per_cpu_pool_cache
{
  slab_magazine *loaded = nullptr;
  slab_magazine *prev = nullptr;
};

class pool_cache;

// Out-of-band slab state, protected by the owner's m_slab_lock (Level 4b1).
// The bitmap never overwrites a freed object, including TYPE_STABLE objects.
struct slab_header : public kbl::doubly_linked_listable<slab_header *>
{

  // Allocation identity stays immutable while any slot is handed out.
  pool_cache *owner_cache = nullptr;
  vm_page *head_page = nullptr;
  void *slots = nullptr;

  // Set bits identify backend-free slots; non_empty_words summarizes them.
  // Bits for slots beyond total_objs always remain clear.
  ktl::array<uint64_t, 8> free_bitmap{};
  uint32_t total_objs = 0;

  // Includes caller-owned, CPU/depot-magazine, and in-transit slots. Only
  // return_slot under the slab lock decrements it. Zero permits detachment.
  uint32_t in_use = 0;
  uint8_t non_empty_words = 0;

  // Exactly one slab list owns an attached header under the 4b1 slab lock.
  enum class membership : uint8_t
  {
    EMPTY,
    PARTIAL,
    FULL,
  };

  membership list = membership::EMPTY;
};

static_assert (sizeof (slab_header) <= 128);

// Snapshot of attached slab capacity/usage plus cumulative alloc/free calls.
// in_use includes magazines; allocations/frees count public API calls only.
struct pool_cache_stats
{
  uint64_t slabs = 0;
  uint64_t total_objects = 0;
  uint64_t in_use = 0;
  uint64_t allocations = 0;
  uint64_t frees = 0;
};

// Callbacks run without slab/depot locks. Construct once per slab slot and
// destroy at slab reclamation, after the TYPE_STABLE grace period if enabled.
using pool_ctor_fn = void (*) (void *) noexcept;
using pool_dtor_fn = void (*) (void *) noexcept;

// Registered caches and their borrowed names have kernel lifetime. Bootstrap
// and init run before publication; alloc/free are then safe across CPUs.
class pool_cache
{
public:
  // Empty constinit-safe storage; init explicitly constructs its lists.
  constexpr pool_cache () noexcept = default;

  // Initialize an unpublished cache after pool_cache_bootstrap (). Requires
  // !in_hard_irq (); returns BAD_STATE for reinit or INVALID_ARGS for invalid
  // size/alignment/policy. Object size and alignment must fit one RAM page.
  [[nodiscard]] lx_status_t init (ktl::string_view name, size_t obj_size,
                                  size_t align,
                                  pool_flags flags = pool_flags::NONE,
                                  pool_ctor_fn ctor = nullptr,
                                  pool_dtor_fn dtor = nullptr) noexcept;

  // Requires !in_hard_irq (); SLEEP additionally requires can_sleep ().
  // Returns a constructed slot or an allocation/flag error. ZERO is rejected
  // with INVALID_ARGS when a constructor is installed. Any blocking backend
  // request occurs after releasing 4b1 locks and preempt_guard.
  [[nodiscard]] lx::result<void *> alloc (alloc_flags flags) noexcept;

  // Returns a live slot from this cache. Requires !in_hard_irq (). Ownership
  // ends here, while construction persists until the slab is reclaimed.
  void free (void *obj) noexcept;

  // Target CPU calls this under preemption exclusion, or an external caller
  // first stops that CPU. Transfers its magazines to the shared depot.
  void drain_cpu (cpu_id_t cpu) noexcept;

  // Requires !in_hard_irq (). Drains a detached depot batch to slab bitmaps,
  // reducing in_use; running CPUs retain their private magazine pairs.
  void reclaim_magazines () noexcept;

  // Requires can_sleep (). Detach empty slabs under 4b1, drop the lock, then
  // wait once per TYPE_STABLE batch before destructing and returning pages.
  void reclaim_empty_slabs () noexcept;

  // Requires !in_hard_irq (); returns a locked slab snapshot and counters.
  [[nodiscard]] pool_cache_stats stats () const noexcept;

  // Immutable geometry published by init ().
  [[nodiscard]] ktl::string_view
  name () const noexcept
  {
    return m_name;
  }

  [[nodiscard]] size_t
  obj_size () const noexcept
  {
    return m_obj_size;
  }

  [[nodiscard]] uint8_t
  slab_order () const noexcept
  {
    return m_slab_order;
  }

private:
  using slab_list = kbl::doubly_linked_list<slab_header *>;
  using mag_list = kbl::doubly_linked_list<slab_magazine *>;

  template <class T>
  using lazy = kbl::lazy_init<T, kbl::lazy_init_check::NONE>;

  [[nodiscard]] bool
  has (pool_flags flag) const noexcept
  {
    return (m_flags & flag) != pool_flags::NONE;
  }

  slab_list &list_for (slab_header *slab) noexcept TA_REQ (m_slab_lock);
  void reclassify (slab_header *slab) noexcept TA_REQ (m_slab_lock);
  void *take_existing_locked () noexcept TA_REQ (m_slab_lock);
  void *take_existing () noexcept;
  size_t take_existing_batch (void **out, size_t max_count) noexcept;
  lx::result<void *> grow (alloc_flags flags) noexcept;
  void return_slot_locked (slab_header *slab, void *obj) noexcept
      TA_REQ (m_slab_lock);
  void return_slot (void *obj) noexcept;
  slab_header *find_slab (void *obj) const noexcept;
  void return_magazine (slab_magazine *magazine) noexcept;
  void release_magazine (slab_magazine *magazine) noexcept;
  void *magazine_alloc () noexcept;

  friend struct pool_registry_traits;

  // CPU-private pairs; explicit-lifetime lists avoid static destructors.
  ktl::array<per_cpu_pool_cache, MAX_CPUS> m_cpus{};
  lazy<slab_list> m_partial_slabs TA_GUARDED (m_slab_lock);
  lazy<slab_list> m_full_slabs TA_GUARDED (m_slab_lock);
  lazy<slab_list> m_empty_slabs TA_GUARDED (m_slab_lock);
  lazy<mag_list> m_full_mags TA_GUARDED (m_depot_lock);
  lazy<mag_list> m_empty_mags TA_GUARDED (m_depot_lock);

  // Immutable geometry and callbacks published by init ().
  size_t m_obj_size = 0;
  size_t m_slot_stride = 0;
  size_t m_align = 0;
  pool_ctor_fn m_ctor = nullptr;
  pool_dtor_fn m_dtor = nullptr;

  // Relaxed counters do not participate in slot lifetime synchronization.
  ktl::atomic<uint64_t> m_allocations{ 0 };
  ktl::atomic<uint64_t> m_frees{ 0 };
  ktl::string_view m_name{};

  // Registry lock owns membership. Attached slab totals require slab lock.
  kbl::lazy_init<kbl::doubly_linked_list_node_state<pool_cache *>,
                 kbl::lazy_init_check::NONE>
      m_registry_node;
  pool_cache_stats m_stats TA_GUARDED (m_slab_lock){};
  pool_flags m_flags = pool_flags::NONE;

  // Level 4b1 locks are never nested with each other. PMM is Level 4b2.
  mutable spin_lock m_slab_lock;
  spin_lock m_depot_lock;
  uint8_t m_slab_order = 0;
  bool m_initialized = false;
};

// Single-CPU bootstrap. Initializes the on-slab header cache first, followed
// by the NO_MAGAZINE magazine cache. Returns an initialization error or LX_OK.
[[nodiscard]] lx_status_t pool_cache_bootstrap () noexcept;

// Applies drain_cpu to every registered cache. Same stopped/owner CPU contract
// as drain_cpu; NO_MAGAZINE caches are excluded from magazine draining.
void pool_cache_drain_cpu_offline (cpu_id_t cpu) noexcept;

// Requires can_sleep (). Reclaims depots and empty slabs across all caches,
// then reaps the bootstrap caches after frontend metadata has returned.
void pool_cache_reclaim_all () noexcept;

#endif // LUME_POOL_CACHE_H
