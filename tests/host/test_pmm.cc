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

// Registration, live bootstrap, Buddy, magazines, grace periods, and heap.

#include "pmm_host.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "arch_host.h"
#include <arch/fdt_mem.h>
#include <arch/acpi_mem.h>
#include <uvm/physmap.h>
#include <lume/kmem.h>
#include <ktl/algorithm.h>

namespace
{

void
check (bool condition, const char *text)
{
  if (!condition)
    {
      fprintf (stderr, "FAIL: %s\n", text);
      abort ();
    }
}

uint64_t
free_pages ()
{
  uint64_t count = 0;
  for (uint8_t i = 0; i < MAX_NUMA_DOMAINS; ++i)
    {
      count += pmm_get_stats (i).free_pages;
    }

  return count;
}

constinit kbl::lazy_init<ktl::array<vm_page, 2048>, kbl::lazy_init_check::NONE>
    g_test_pages;

// ---- Physical identity, ordering, and Buddy boundary invariants. ----

void
registration ()
{
  ktl::array<vm_page, 2048> &pages = g_test_pages.initialize ();
  pmm_reset_for_boot ();
  check (pmm_register_region (pfn_t{ 2048 }, pfn_t{ 3072 },
                              pages.data () + 1024, 1)
             == LX_OK,
         "upper segment");
  check (pmm_register_region (pfn_t{ 1024 }, pfn_t{ 2048 }, pages.data (), 0)
             == LX_OK,
         "sorted insertion");
  check (pages[1024].seg_id == 1, "repair segment identity");
  check (pmm_register_region (pfn_t{ 1024 }, pfn_t{ 1025 }, pages.data ())
             == LX_ERR_ALREADY_EXISTS,
         "overlap rejected");
  check (pmm_register_region (pfn_t{ 3 }, pfn_t{ 3 }, pages.data ())
             == LX_ERR_INVALID_ARGS,
         "empty rejected");
  check (pmm_physseg_count () == 2 && pfn_to_page (pfn_t{ 3072 }) == nullptr,
         "binary lookup bounds");
  check (paddr_to_page (paddr_t{ 0x7000000 }) == nullptr, "MMIO hole");
  for (size_t i = 0; i < pages.size (); ++i)
    {
      check (pfn_to_page (page_to_pfn (&pages[i])) == &pages[i],
             "PFN roundtrip");
      check (paddr_to_page (page_to_paddr (&pages[i])) == &pages[i],
             "PA roundtrip");
    }

  for (uint8_t order = 0; order <= PMM_MAX_ORDER; ++order)
    {
      lx::result<vm_page *> r = pmm_alloc_pages (order, alloc_flags::NOSLEEP);
      check (r.is_ok (), "all Buddy orders");
      pmm_free_pages (r.value (), order);
      check (pmm_get_stats (0).non_empty_mask == (1u << PMM_MAX_ORDER),
             "maximal coalesce and bitmap");
    }
  lx::result<vm_page *> a
      = pmm_alloc_pages (10, alloc_flags::NOSLEEP, false, 0);
  lx::result<vm_page *> b
      = pmm_alloc_pages (10, alloc_flags::NOSLEEP, false, 0);
  check (a.is_ok () && b.is_ok () && a.value ()->domain_id == 0
             && b.value ()->domain_id == 1,
         "NUMA fallback");
  check (pmm_alloc_page (alloc_flags::NOSLEEP).status_value ()
             == LX_ERR_NO_MEMORY,
         "nonblocking exhaustion");
  pmm_free_pages (a.value (), 10);
  pmm_free_pages (b.value (), 10);
  pmm_reset_for_boot ();
  check (pmm_register_region (pfn_t{ 1024 }, pfn_t{ 1536 }, pages.data ())
             == LX_OK,
         "left boundary");
  check (
      pmm_register_region (pfn_t{ 1536 }, pfn_t{ 2048 }, pages.data () + 512)
          == LX_OK,
      "right boundary");
  check (pmm_alloc_pages (10, alloc_flags::NOSLEEP).status_value ()
             == LX_ERR_NO_MEMORY,
         "no cross-segment merge");
  pmm_reset_for_boot ();
}

// ---- SRAT parser adapter and binary FDT construction ----

// Read-only parser adapter over a borrowed test table (or an absent table).
class test_srat_parser final : public acpi_lite::acpi_parser_interface
{
public:
  // The caller retains ownership of the table throughout discovery.
  explicit test_srat_parser (const acpi_lite::acpi_sdt_header *table) noexcept
      : m_table (table)
  {
  }

  // Enumerate the optional borrowed table through the production interface.
  [[nodiscard]] size_t
  num_tables () const override
  {
    return m_table == nullptr ? 0 : 1;
  }

  // Only index zero can name a table; all other indices are absent.
  [[nodiscard]] const acpi_lite::acpi_sdt_header *
  get_table_at_index (size_t index) const override
  {
    return index == 0 ? m_table : nullptr;
  }

private:
  const acpi_lite::acpi_sdt_header *m_table;
};

// Fixed-capacity, spec-compliant FDT v17 builder used only by this test.
class fdt_builder
{
public:
  static constexpr uint32_t FDT_MAGIC = 0xd00dfeed;
  static constexpr uint32_t FDT_BEGIN_NODE = 1;
  static constexpr uint32_t FDT_END_NODE = 2;
  static constexpr uint32_t FDT_PROP = 3;
  static constexpr uint32_t FDT_END = 9;

  // Append a node-opening token and its padded name.
  void
  begin_node (ktl::string_view name)
  {
    push_struct_be32 (FDT_BEGIN_NODE);
    for (const char ch : name)
      {
        push_struct_byte (static_cast<uint8_t> (ch));
      }

    push_struct_byte (0);
    align_struct4 ();
  }

  // Close the current node.
  void
  end_node ()
  {
    push_struct_be32 (FDT_END_NODE);
  }

  // Append one property and intern its name in the string block.
  void
  prop_bytes (ktl::string_view name, ktl::span<const uint8_t> data)
  {
    const uint32_t name_off = add_string (name);
    push_struct_be32 (FDT_PROP);
    push_struct_be32 (static_cast<uint32_t> (data.size ()));
    push_struct_be32 (name_off);
    for (const uint8_t b : data)
      {
        push_struct_byte (b);
      }

    align_struct4 ();
  }

  // Encode a one-cell integer property.
  void
  prop_u32 (ktl::string_view name, uint32_t val)
  {
    const ktl::array<uint8_t, 4> buf{
      static_cast<uint8_t> (val >> 24),
      static_cast<uint8_t> (val >> 16),
      static_cast<uint8_t> (val >> 8),
      static_cast<uint8_t> (val),
    };
    prop_bytes (name, buf);
  }

  // Encode a bounded vector of big-endian cells.
  void
  prop_u32_list (ktl::string_view name, ktl::span<const uint32_t> vals)
  {
    ktl::array<uint8_t, 64> buf{};
    check (vals.size () * 4 <= buf.size (), "u32 list fits");
    for (size_t i = 0; i < vals.size (); ++i)
      {
        buf[i * 4 + 0] = static_cast<uint8_t> (vals[i] >> 24);
        buf[i * 4 + 1] = static_cast<uint8_t> (vals[i] >> 16);
        buf[i * 4 + 2] = static_cast<uint8_t> (vals[i] >> 8);
        buf[i * 4 + 3] = static_cast<uint8_t> (vals[i]);
      }

    prop_bytes (name,
                ktl::span<const uint8_t> (buf.data (), vals.size () * 4));
  }

  // Encode an address/length reg tuple with two cells per value.
  void
  prop_u64_pair (ktl::string_view name, uint64_t a, uint64_t b)
  {
    const ktl::array<uint32_t, 4> cells{
      static_cast<uint32_t> (a >> 32),
      static_cast<uint32_t> (a),
      static_cast<uint32_t> (b >> 32),
      static_cast<uint32_t> (b),
    };
    prop_u32_list (name, cells);
  }

  // Encode a NUL-terminated string property.
  void
  prop_string (ktl::string_view name, ktl::string_view val)
  {
    ktl::array<uint8_t, 64> buf{};
    check (val.size () + 1 <= buf.size (), "string fits");
    for (size_t i = 0; i < val.size (); ++i)
      {
        buf[i] = static_cast<uint8_t> (val[i]);
      }
    buf[val.size ()] = 0;
    prop_bytes (name, ktl::span<const uint8_t> (buf.data (), val.size () + 1));
  }

  // Encode a present, zero-length property (such as ranges).
  void
  prop_empty (ktl::string_view name)
  {
    prop_bytes (name, {});
  }

  // Return the completed binary FDT view, borrowed from this builder.
  [[nodiscard]] ktl::span<const uint8_t>
  finish ()
  {
    push_struct_be32 (FDT_END);

    constexpr uint32_t hdr_size = 40;
    constexpr uint32_t rsvmap_size = 32; // terminating (0, 0) entry
    const uint32_t off_mem_rsvmap = hdr_size;
    const uint32_t off_dt_struct = off_mem_rsvmap + rsvmap_size;
    const uint32_t size_dt_struct = static_cast<uint32_t> (m_struct_len);
    const uint32_t off_dt_strings = off_dt_struct + size_dt_struct;
    const uint32_t size_dt_strings = static_cast<uint32_t> (m_strings_len);
    const uint32_t total_size = off_dt_strings + size_dt_strings;

    check (total_size <= m_blob.size (), "fdt blob fits");
    memset (m_blob.data (), 0, total_size);

    write_blob_be32 (0, FDT_MAGIC);
    write_blob_be32 (4, total_size);
    write_blob_be32 (8, off_dt_struct);
    write_blob_be32 (12, off_dt_strings);
    write_blob_be32 (16, off_mem_rsvmap);
    write_blob_be32 (20, 17); // version
    write_blob_be32 (24, 16); // last_comp_version
    write_blob_be32 (28, 0);  // boot_cpuid_phys
    write_blob_be32 (32, size_dt_strings);
    write_blob_be32 (36, size_dt_struct);

    write_blob_be32 (off_mem_rsvmap + 4, 0x600000);
    write_blob_be32 (off_mem_rsvmap + 12, 4096);
    memcpy (m_blob.data () + off_dt_struct, m_struct.data (), m_struct_len);
    memcpy (m_blob.data () + off_dt_strings, m_strings.data (), m_strings_len);
    return ktl::span<const uint8_t> (m_blob.data (), total_size);
  }

private:
  void
  push_struct_byte (uint8_t b)
  {
    check (m_struct_len < m_struct.size (), "struct buffer fits");
    m_struct[m_struct_len++] = b;
  }

  void
  push_struct_be32 (uint32_t v)
  {
    push_struct_byte (static_cast<uint8_t> (v >> 24));
    push_struct_byte (static_cast<uint8_t> (v >> 16));
    push_struct_byte (static_cast<uint8_t> (v >> 8));
    push_struct_byte (static_cast<uint8_t> (v));
  }

  void
  align_struct4 ()
  {
    while ((m_struct_len & 3u) != 0)
      {
        push_struct_byte (0);
      }
  }

  uint32_t
  add_string (ktl::string_view s)
  {
    const uint32_t off = static_cast<uint32_t> (m_strings_len);
    check (m_strings_len + s.size () + 1 <= m_strings.size (),
           "strings buffer fits");
    for (const char ch : s)
      {
        m_strings[m_strings_len++] = static_cast<uint8_t> (ch);
      }
    m_strings[m_strings_len++] = 0;
    return off;
  }

  void
  write_blob_be32 (size_t off, uint32_t v)
  {
    m_blob[off + 0] = static_cast<uint8_t> (v >> 24);
    m_blob[off + 1] = static_cast<uint8_t> (v >> 16);
    m_blob[off + 2] = static_cast<uint8_t> (v >> 8);
    m_blob[off + 3] = static_cast<uint8_t> (v);
  }

  ktl::array<uint8_t, 4096> m_struct{};
  size_t m_struct_len = 0;
  ktl::array<uint8_t, 1024> m_strings{};
  size_t m_strings_len = 0;
  ktl::array<uint8_t, 6144> m_blob{};
};

// Check descriptor-page edges where counting metadata pages as payload
// previously wasted a usable page (33 pages must yield 32 usable frames).
void
metadata_carve_out ()
{
  const paddr_t base = pmm_host_segments ().front ().base;
  for (size_t total : ktl::array<size_t, 3>{ 33, 34, 66 })
    {
      pmm_boot_map map;
      check (map.add_ram (base, total * PAGE_SIZE) == LX_OK,
             "metadata boundary RAM range");
      check (map.finalize_and_register () == LX_OK,
             "metadata boundary bootstrap");

      const size_t usable = pmm_get_stats (0).total_pages;
      const size_t metadata
          = (usable * sizeof (vm_page) + PAGE_SIZE - 1) / PAGE_SIZE;
      const size_t next_metadata
          = ((usable + 1) * sizeof (vm_page) + PAGE_SIZE - 1) / PAGE_SIZE;
      check (usable + metadata <= total && usable + 1 + next_metadata > total,
             "maximal usable page count with exact descriptor sizing");
      check (paddr_to_page (base) == nullptr
                 && paddr_to_page (
                        paddr_t{ base.value () + metadata * PAGE_SIZE })
                        != nullptr,
             "metadata pages excluded from registered payload");
      pmm_reset_for_boot ();
    }

  // A single-page RAM map cannot self-host its descriptor page.
  {
    pmm_boot_map tiny;
    check (tiny.add_ram (base, PAGE_SIZE) == LX_OK, "tiny RAM range");
    check (tiny.finalize_and_register () == LX_ERR_NO_MEMORY,
           "single-page RAM map fails");
  }

  // A 1-page gap between reservations is skipped while usable RAM succeeds.
  {
    pmm_boot_map gapped;
    check (gapped.add_ram (base, 36 * PAGE_SIZE) == LX_OK, "gapped RAM");
    check (gapped.reserve (paddr_t{ base.value () + PAGE_SIZE }, 2 * PAGE_SIZE)
               == LX_OK,
           "reserve leaving 1-page leading gap");
    check (gapped.finalize_and_register () == LX_OK,
           "1-page gap skipped when larger RAM exists");
    check (pmm_get_stats (0).total_pages == 32
               && paddr_to_page (base) == nullptr,
           "gapped map registers only the usable 32 frames");
    pmm_reset_for_boot ();
  }
}

// ---- End-to-end platform discovery and self-bootstrap ----

void
bootstrap ()
{
  fdt_builder fdt;
  fdt.begin_node ("");
  fdt.prop_u32 ("#address-cells", 2);
  fdt.prop_u32 ("#size-cells", 2);
  for (const pmm_host_segment &s : pmm_host_segments ())
    {
      fdt.begin_node (s.base.value () == 0x400000
                          ? "memory@400000"
                          : (s.base.value () == 0x2400000 ? "memory@2400000"
                                                          : "memory@5000000"));
      fdt.prop_string ("device_type", "memory");
      fdt.prop_u64_pair ("reg", s.base.value (), s.size);
      fdt.prop_u32 ("numa-node-id", s.base.value () == 0x5000000 ? 42 : 7);
      fdt.end_node ();
    }

  fdt.begin_node ("reserved-memory");
  fdt.prop_u32 ("#address-cells", 2);
  fdt.prop_u32 ("#size-cells", 2);
  fdt.prop_empty ("ranges");
  fdt.begin_node ("kernel@700000");
  fdt.prop_u64_pair ("reg", 0x700000, 4096);
  fdt.end_node ();
  fdt.end_node ();
  fdt.end_node ();
  const ktl::span<const uint8_t> bytes = fdt.finish ();
  devicetree::devicetree dt (bytes);
  pmm_boot_map map;
  check (riscv_fdt_discover_memory (dt, map) == LX_OK, "real FDT discovery");
  ktl::array<uint8_t, 512> buf{};
  size_t length = 0;
  auto append = [&] (const auto &item)
    {
      memcpy (buf.data () + length, &item, sizeof (item));
      length += sizeof (item);
    };
  using namespace acpi_lite;
  acpi_srat_table header{};
  header.header.sig = acpi_srat_table::SIGNATURE;
  header.reserved = 1;
  append (header);
  for (const pmm_host_segment &s : pmm_host_segments ())
    {
      acpi_srat_memory_affinity_entry m{};
      m.header = { ACPI_SRAT_TYPE_MEMORY_AFFINITY, sizeof (m) };
      m.flags = ACPI_SRAT_FLAG_ENABLED;
      m.base_address_low = static_cast<uint32_t> (s.base.value ());
      m.length_low = static_cast<uint32_t> (s.size);
      m.proximity_domain = s.base.value () == 0x5000000 ? 42 : 7;
      append (m);
    }
  acpi_srat_processor_x2apic_affinity_entry cpu{};
  cpu.header = { ACPI_SRAT_TYPE_PROCESSOR_X2APIC_AFFINITY, sizeof (cpu) };
  cpu.flags = ACPI_SRAT_FLAG_ENABLED;
  cpu.proximity_domain = 42;
  cpu.x2apic_id = 300;
  append (cpu);
  acpi_srat_table *srat = reinterpret_cast<acpi_srat_table *> (buf.data ());
  srat->header.length = static_cast<uint32_t> (length);
  srat->header.checksum = acpi_checksum (buf.data (), length);
  lx::result<x86_numa_info> info = x86_srat_discover_memory (srat, map);
  check (info.is_ok ()
             && info.value ().domain_for_apic (300)
                    == ktl::optional<uint8_t>{ 1 },
         "real SRAT with sparse domain IDs");
  const test_srat_parser parser (&srat->header);
  lx::result<x86_numa_info> parsed = x86_srat_discover_memory (parser, map);
  check (parsed.is_ok ()
             && parsed.value ().domain_for_apic (300)
                    == ktl::optional<uint8_t>{ 1 },
         "SRAT parser-interface overload");

  const test_srat_parser absent (nullptr);
  check (x86_srat_discover_memory (absent, map).status_value ()
             == LX_ERR_NOT_FOUND,
         "SRAT parser reports absent table");

  check (map.finalize_and_register () == LX_OK, "self bootstrap");
  check (map.finalize_and_register () == LX_ERR_BAD_STATE,
         "bootstrap is one-shot");
  check (paddr_to_page (paddr_t{ 0x600000 }) == nullptr
             && paddr_to_page (paddr_t{ 0x700000 }) == nullptr,
         "FDT memreserve and reserved-memory excluded");
  for (const pmm_host_segment &s : pmm_host_segments ())
    {
      check (paddr_to_page (s.base) == nullptr,
             "descriptor carve-out excluded");
    }

  check (paddr_to_page (paddr_t{ 0x2000000 }) == nullptr
             && paddr_to_page (paddr_t{ 0x4000000 }) == nullptr,
         "MMIO holes between RAM segments");
  check (free_pages () > 11000, "boot registered usable pages");
  printf ("bootstrap: %u physsegs, %llu free pages\n", pmm_physseg_count (),
          static_cast<unsigned long long> (free_pages ()));
}

// ---- All orders, ZERO, per-tail release checks, and randomized reuse. ----

void
buddy_and_metadata ()
{
  const uint64_t baseline = free_pages ();
  for (uint8_t order = 0; order <= PMM_MAX_ORDER; ++order)
    {
      lx::result<vm_page *> r = pmm_alloc_pages (
          order, alloc_flags::NOSLEEP | alloc_flags::ZERO, true);
      check (r.is_ok (), "live Buddy order");
      vm_page *head = r.value ();
      const size_t size = PAGE_SIZE * (size_t{ 1 } << order);
      uint8_t *data
          = static_cast<uint8_t *> (phys_to_virt (page_to_paddr (head)));
      check (
          ktl::all_of (data, data + size, [] (uint8_t x) { return x == 0; }),
          "zero full Buddy block");
      memset (data, 0xab, size);
      check ((page_to_pfn (head).value () & ((uint64_t{ 1 } << order) - 1))
                 == 0,
             "block physical alignment");
      if (order != 0)
        {
          check (uvm_pages_can_free_block (head, order), "compound validator");
          vm_page *tail = head + (size_t{ 1 } << order) - 1;
          tail->pin_count.store (1);
          check (!uvm_pages_can_free_block (head, order), "pinned tail");
          tail->pin_count.store (0);
          tail->wire_count = 1;
          check (!uvm_pages_can_free_block (head, order), "wired tail");
          tail->wire_count = 0;
          tail->mdpage.mdpg_first.pv_pmap
              = reinterpret_cast<pmap *> (uintptr_t{ 1 });
          check (!uvm_pages_can_free_block (head, order), "mapped tail");
          tail->mdpage.mdpg_first.pv_pmap = nullptr;
          tail->pqflags = page_qflags::ACTIVE;
          check (!uvm_pages_can_free_block (head, order), "active tail");
          tail->pqflags = page_qflags::NONE;
          const buddy_page_flags saved_flags = head->buddy_flags;
          head->buddy_flags = saved_flags | buddy_page_flags::FREE;
          check (!uvm_pages_can_free_block (head, order),
                 "corrupted head flags rejected");
          head->buddy_flags = saved_flags;
          check (tail->owner.compound_head == head, "compound tail owner");
        }

      pmm_free_pages (head, order);
      check (free_pages () == baseline, "Buddy leak check");
    }

  uint64_t rng = 123;
  // One live random-stress allocation; a null page means an empty slot.
  struct held
  {
    vm_page *page = nullptr;
    uint8_t order = 0;
  };
  ktl::array<held, 64> live{};
  for (size_t i = 0; i < 12000; ++i)
    {
      rng = rng * 6364136223846793005ULL + 1;
      held &h = live[(rng >> 32) % live.size ()];
      if (h.page != nullptr)
        {
          pmm_free_pages (h.page, h.order);
          h.page = nullptr;
        }
      else
        {
          const uint8_t order = static_cast<uint8_t> ((rng >> 40) % 11);
          lx::result<vm_page *> r
              = pmm_alloc_pages (order, alloc_flags::NOSLEEP);
          if (r.is_ok ())
            {
              h = { r.value (), order };
            }
          else
            {
              check (r.error_value () == LX_ERR_NO_MEMORY,
                     "random OOM status");
            }
        }
    }

  for (held &h : live)
    {
      if (h.page != nullptr)
        {
          pmm_free_pages (h.page, h.order);
        }
    }

  check (free_pages () == baseline, "random Buddy split/coalesce");
}

constinit ktl::atomic<size_t> g_woken{ 0 };
void *
sleeper (void *arg)
{
  const cpu_id_t id
      = static_cast<cpu_id_t> (reinterpret_cast<uintptr_t> (arg));
  pmm_host_bind_cpu (id);
  lx::result<vm_page *> page = pmm_alloc_page (alloc_flags::SLEEP, true);
  check (page.is_ok (), "sleep allocation");
  pmm_free_page (page.value ());
  g_woken.fetch_add (1);
  pmm_host_leave_cpu ();
  return nullptr;
}

// ---- Cross-domain OOM wait publication and batch wakeup. ----

void
sleep_wake ()
{
  ktl::array<vm_page *, 16384> pages{};
  size_t count = 0;
  const uint64_t baseline = free_pages ();
  while (true)
    {
      lx::result<vm_page *> r = pmm_alloc_page (alloc_flags::NOSLEEP);
      if (r.is_error ())
        {
          check (r.error_value () == LX_ERR_NO_MEMORY, "exhaust status");
          break;
        }
      pages[count++] = r.value ();
    }

  pmm_host_leave_cpu ();
  constexpr size_t workers = MAX_CPUS < 4 ? MAX_CPUS : 4;
  ktl::array<pthread_t, workers> threads{};
  for (size_t i = 0; i < workers; ++i)
    {
      check (pthread_create (&threads[i], nullptr, sleeper,
                             reinterpret_cast<void *> (
                                 i + 1 == workers ? MAX_CPUS - 1 : i))
                 == 0,
             "create sleepers");
    }

  while (pmm_get_stats (0).waiter_count < workers)
    {
      sched_yield ();
    }

  // All wait on domain 0. The released page belongs to fallback domain 1.
  size_t release = 0;
  while (release < count && pages[release]->domain_id != 1)
    {
      ++release;
    }

  check (release < count, "fallback free available");
  pmm_free_page (pages[release]);
  pages[release] = nullptr;
  for (pthread_t &t : threads)
    {
      check (pthread_join (t, nullptr) == 0, "join sleepers");
    }

  check (g_woken.load () == workers, "no lost cross-domain wakeups");
  for (size_t i = 0; i < count; ++i)
    {
      if (pages[i] != nullptr)
        {
          pmm_free_page (pages[i]);
        }
    }

  pmm_host_bind_cpu (0);
  check (free_pages () == baseline, "sleep batch leak check");
}

// A full page of pointer-sized slots exercises all eight free-bitmap words.
constinit pool_cache g_bitmap_cache;

void
bitmap_slots ()
{
  check (g_bitmap_cache.init ("bitmap", sizeof (void *), alignof (void *),
                              pool_flags::NO_MAGAZINE)
             == LX_OK,
         "bitmap cache init");

  ktl::array<void *, PAGE_SIZE / sizeof (void *)> objects{};
  ktl::array<bool, PAGE_SIZE / sizeof (void *)> seen{};
  for (void *&object : objects)
    {
      lx::result<void *> result = g_bitmap_cache.alloc (alloc_flags::NOSLEEP);
      check (result.is_ok (), "bitmap allocation across every word");
      object = result.value ();
      const size_t index
          = (virt_to_phys (object).value () % PAGE_SIZE) / sizeof (void *);
      check (!seen[index], "free bitmap never hands out a duplicate slot");
      seen[index] = true;
    }

  check (g_bitmap_cache.stats ().slabs == 1
             && g_bitmap_cache.stats ().in_use == objects.size (),
         "all 512 slots fit in a single payload page");

  for (void *object : objects)
    {
      g_bitmap_cache.free (object);
    }
  check (g_bitmap_cache.stats ().in_use == 0, "all bitmap bits returned");
  pool_cache_reclaim_all ();
}

// Multi-page slab cache (1500B -> order 2 = 16 KiB, 10 slots/slab) exercises
// compound tail lookup in find_slab () and NUMA-local backing allocation.
constinit pool_cache g_multipage_cache;

void
multipage_and_numa_slabs ()
{
  check (g_multipage_cache.init ("multipage-1500", 1500, 64,
                                 pool_flags::NO_MAGAZINE)
             == LX_OK,
         "multipage cache init");
  check (g_multipage_cache.slab_order () == 2
             && g_multipage_cache.obj_size () == 1500,
         "multipage cache selects order 2");

  // Bind current CPU to NUMA domain 1 to verify domain-local slab growth.
  cur_cpu ()->numa_domain_id = 1;

  ktl::array<void *, 10> slots{};
  bool saw_compound_tail = false;
  for (size_t i = 0; i < slots.size (); ++i)
    {
      lx::result<void *> result
          = g_multipage_cache.alloc (alloc_flags::NOSLEEP | alloc_flags::ZERO);
      check (result.is_ok (), "multipage slab slot allocation");
      slots[i] = result.value ();
      memset (slots[i], static_cast<int> (0x30 + i), 1500);

      vm_page *pg = paddr_to_page (virt_to_phys (slots[i]));
      check (pg != nullptr && pg->domain_id == 1,
             "slab backing honors current CPU NUMA domain");
      if ((pg->buddy_flags & buddy_page_flags::COMPOUND_TAIL)
          != buddy_page_flags::NONE)
        {
          saw_compound_tail = true;
        }
    }

  check (saw_compound_tail, "multipage slab spans compound tail pages");
  check (g_multipage_cache.stats ().slabs == 1
             && g_multipage_cache.stats ().in_use == slots.size (),
         "all 10 objects fit inside a single 16 KiB slab");

  for (void *slot : slots)
    {
      g_multipage_cache.free (slot);
    }

  cur_cpu ()->numa_domain_id = 0;
  check (g_multipage_cache.stats ().in_use == 0, "multipage slots returned");
  pool_cache_reclaim_all ();
}

constinit pool_cache g_cache;
constinit pool_cache g_stable;
constinit ktl::atomic<uint64_t> g_ctor_count{ 0 };
constinit ktl::atomic<uint64_t> g_dtor_count{ 0 };

// The magic remains readable after free until the TYPE_STABLE grace period.
struct stable_object
{
  uint64_t magic = 0xabcdef0123456789ULL;
};

void
stable_ctor (void *p) noexcept
{
  ::new (p) stable_object{};
  g_ctor_count.fetch_add (1);
}

void
stable_dtor (void *p) noexcept
{
  static_cast<stable_object *> (p)->~stable_object ();
  g_dtor_count.fetch_add (1);
}

void *
magazine_worker (void *arg)
{
  const cpu_id_t id
      = static_cast<cpu_id_t> (reinterpret_cast<uintptr_t> (arg));
  pmm_host_bind_cpu (id);
  ktl::array<void *, 100> objects{};
  for (size_t pass = 0; pass < 100; ++pass)
    {
      for (void *&object : objects)
        {
          lx::result<void *> r = g_cache.alloc (alloc_flags::SLEEP);
          check (r.is_ok (), "concurrent pool allocation");
          object = r.value ();
          memset (object, static_cast<int> (id), 64);
        }

      for (void *object : objects)
        {
          g_cache.free (object);
        }

      if ((pass % 10) == 0)
        {
          g_cache.reclaim_magazines ();
        }
    }

  pool_cache_drain_cpu_offline (id);
  pmm_host_leave_cpu ();
  return nullptr;
}

constinit ktl::atomic<stable_object *> g_reader_ptr{ nullptr };
constinit ktl::atomic<bool> g_reader_ready{ false };
constinit ktl::atomic<bool> g_reader_release{ false };
constinit ktl::atomic<bool> g_reclaim_done{ false };
[[maybe_unused]] void *
stable_reader (void *)
{
  pmm_host_bind_cpu (1);
  {
    preempt_guard preempt;
    stable_object *p = g_reader_ptr.load ();
    g_reader_ready.store (true);
    while (!g_reader_release.load ())
      {
        check (p->magic == 0xabcdef0123456789ULL,
               "TYPE_STABLE reader content preserved");
        arch_pause ();
      }
  }

  const arch_irq_state_t irq = arch_irq_save ();
  cur_cpu ()->note_quiescent_state ();
  arch_irq_restore (irq);
  pmm_host_leave_cpu ();
  return nullptr;
}

[[maybe_unused]] void *
stable_reaper (void *)
{
  pmm_host_bind_cpu (0);
  g_stable.reclaim_empty_slabs ();
  g_reclaim_done.store (true);
  pmm_host_leave_cpu ();
  return nullptr;
}

constinit pool_cache g_slow_cache;
void *
slow_pool_worker (void *)
{
  pmm_host_bind_cpu (0);
  lx::result<void *> r = g_slow_cache.alloc (alloc_flags::SLEEP);
  check (r.is_ok (), "blocking slab grow");
  g_slow_cache.free (r.value ());
  pmm_host_leave_cpu ();
  return nullptr;
}

void
pool_sleep_path ()
{
  check (g_slow_cache.init ("sleep-test", 128, 16, pool_flags::NO_MAGAZINE)
             == LX_OK,
         "sleep cache init");
  lx::result<void *> warm = g_slow_cache.alloc (alloc_flags::NOSLEEP);
  check (warm.is_ok (), "warm header cache");
  g_slow_cache.free (warm.value ());
  g_slow_cache.reclaim_empty_slabs ();
  ktl::array<vm_page *, 16384> pages{};
  size_t count = 0;
  while (true)
    {
      lx::result<vm_page *> r = pmm_alloc_page (alloc_flags::NOSLEEP);
      if (r.is_error ())
        {
          check (r.error_value () == LX_ERR_NO_MEMORY, "pool exhaustion");
          break;
        }
      pages[count++] = r.value ();
    }

  check (g_slow_cache.alloc (alloc_flags::NOSLEEP).status_value ()
             == LX_ERR_NO_MEMORY,
         "failed slab grow returns its header");
  pmm_host_leave_cpu ();
  pthread_t worker{};
  check (pthread_create (&worker, nullptr, slow_pool_worker, nullptr) == 0,
         "create blocking slab allocator");
  while (pmm_get_stats (0).waiter_count == 0)
    {
      sched_yield ();
    }

  check (count >= 4, "batch pages available");
  for (size_t i = 0; i < 4; ++i)
    {
      pmm_free_page (pages[--count]);
    }

  check (pthread_join (worker, nullptr) == 0, "blocking slab grow completes");
  for (size_t i = 0; i < count; ++i)
    {
      pmm_free_page (pages[i]);
    }

  pmm_host_bind_cpu (0);
  pool_cache_reclaim_all ();
}

// ---- Magazine contention, backend SLEEP, and TYPE_STABLE grace periods. ----

void
pools ()
{
  const uint64_t baseline = free_pages ();
  check (pool_cache_bootstrap () == LX_OK, "pool bootstrap");
  bitmap_slots ();
  check (free_pages () == baseline, "bitmap cache zero leak");
  multipage_and_numa_slabs ();
  check (free_pages () == baseline, "multipage NUMA slab zero leak");
  check (g_cache.init ("test", 64, 64) == LX_OK, "cache init");
  pmm_host_leave_cpu ();
  constexpr size_t workers = MAX_CPUS < 4 ? MAX_CPUS : 4;
  ktl::array<pthread_t, workers> threads{};
  for (size_t i = 0; i < workers; ++i)
    {
      check (pthread_create (&threads[i], nullptr, magazine_worker,
                             reinterpret_cast<void *> (
                                 i + 1 == workers ? MAX_CPUS - 1 : i))
                 == 0,
             "magazine worker");
    }

  for (pthread_t &t : threads)
    {
      check (pthread_join (t, nullptr) == 0, "magazine join");
    }

  pmm_host_bind_cpu (0);
  pool_cache_reclaim_all ();
  check (g_cache.stats ().in_use == 0 && g_cache.stats ().slabs == 0,
         "cache fully drained");
  check (free_pages () == baseline, "bootstrap caches zero leak");
  pool_sleep_path ();
  check (free_pages () == baseline, "blocking slab path zero leak");
  check (g_stable.init ("stable", sizeof (stable_object),
                        alignof (stable_object), pool_flags::TYPE_STABLE,
                        stable_ctor, stable_dtor)
             == LX_OK,
         "stable init");
  check (
      g_stable.alloc (alloc_flags::NOSLEEP | alloc_flags::ZERO).status_value ()
          == LX_ERR_INVALID_ARGS,
      "ZERO rejected on constructed cache");
  lx::result<void *> object = g_stable.alloc (alloc_flags::NOSLEEP);
  check (object.is_ok (), "stable object");
  g_reader_ptr.store (static_cast<stable_object *> (object.value ()));
  if constexpr (MAX_CPUS > 1)
    {
      pthread_t reader{};
      pthread_t reaper{};
      pmm_host_leave_cpu ();
      check (pthread_create (&reader, nullptr, stable_reader, nullptr) == 0,
             "stable reader");
      while (!g_reader_ready.load ())
        {
          sched_yield ();
        }

      pmm_host_bind_cpu (0);
      g_stable.free (object.value ());
      check (g_dtor_count.load () == 0, "no eager destructor");
      g_stable.reclaim_empty_slabs ();
      check (g_stable.stats ().in_use != 0, "magazine slots keep slab alive");
      pool_cache_drain_cpu_offline (0);
      g_stable.reclaim_magazines ();
      pmm_host_leave_cpu ();
      check (pthread_create (&reaper, nullptr, stable_reaper, nullptr) == 0,
             "stable reaper");
      usleep (10000);
      check (!g_reclaim_done.load (), "reclaim waits for reader");
      g_reader_release.store (true);
      check (pthread_join (reader, nullptr) == 0
                 && pthread_join (reaper, nullptr) == 0,
             "grace period joins");
      pmm_host_bind_cpu (0);
    }
  else
    {
      g_stable.free (object.value ());
      g_stable.reclaim_empty_slabs ();
      check (g_stable.stats ().in_use != 0, "magazine slots keep slab alive");
      pool_cache_drain_cpu_offline (0);
      g_stable.reclaim_magazines ();
      g_stable.reclaim_empty_slabs ();
    }

  pool_cache_reclaim_all ();
  check (g_ctor_count.load () == g_dtor_count.load (),
         "construct once, destruct after grace period");
  check (free_pages () == baseline, "TYPE_STABLE zero leak");
}

// Small constructed payload used to verify typed heap construction/release.
struct heap_object
{
  int value;

  // Initialize a visible payload through kmem_new argument forwarding.
  explicit heap_object (int v) : value (v) {}
};

// ---- Every size class, large contiguous blocks, and typed allocation. ----

void
heap ()
{
  const uint64_t baseline = free_pages ();
  check (kmem_init () == LX_OK, "kmem init");
  check (kmem_alloc (0, alloc_flags::NOSLEEP).status_value ()
             == LX_ERR_INVALID_ARGS,
         "zero size error");
  check (kmem_alloc ((PAGE_SIZE << PMM_MAX_ORDER) + 1, alloc_flags::NOSLEEP)
                 .status_value ()
             == LX_ERR_OUT_OF_RANGE,
         "oversize heap error");
  for (size_t size = 1; size <= 4096; ++size)
    {
      lx::result<void *> r
          = kmem_alloc (size, alloc_flags::NOSLEEP | alloc_flags::ZERO);
      check (r.is_ok (), "all heap sizes");
      uint8_t *p = static_cast<uint8_t *> (r.value ());
      check (ktl::all_of (p, p + size, [] (uint8_t b) { return b == 0; }),
             "heap zero");
      memset (p, 0x6d, size);
      kmem_free (p, size);
    }

  for (size_t size = 8192; size <= (PAGE_SIZE << PMM_MAX_ORDER); size *= 2)
    {
      lx::result<void *> r
          = kmem_alloc (size, alloc_flags::NOSLEEP | alloc_flags::ZERO);
      check (r.is_ok (), "large heap");
      kmem_free (r.value (), size);
    }
  lx::result<heap_object *> p
      = kmem_new<heap_object> (alloc_flags::NOSLEEP, 42);
  check (p.is_ok () && p.value ()->value == 42, "typed placement allocation");
  kmem_delete (p.value ());
  kmem_free (nullptr, 0);
  pool_cache_drain_cpu_offline (0);
  pool_cache_reclaim_all ();
  check (free_pages () == baseline, "all heap classes zero leak");
}

} // namespace

int
main ()
{
  alarm (90);
  check (pmm_host_init () == LX_OK, "host mmap init");
  registration ();
  metadata_carve_out ();
  bootstrap ();
  buddy_and_metadata ();
  sleep_wake ();
  pools ();
  heap ();
  pmm_reset_for_boot ();
  pmm_host_leave_cpu ();
  pmm_host_shutdown ();
  printf ("test_pmm NR_CPUS=%zu: ALL PASSED\n", MAX_CPUS);
}
