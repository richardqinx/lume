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
// Host platform verification suite for Lume's Interrupt Subsystem:
// 1. x86-64 ACPI MADT binary table parser, ISA overrides & x86_madt_init_irqs
// 2. RISC-V64 FDT binary blob parser & riscv_fdt_init_irqs (PLIC, AIA Direct,
//    AIA IMSIC + APLIC MSI with M-mode filtering)
// 3. Real RISC-V64 APLIC MMIO register-level simulation (Direct DM=0 & MSI DM=1)

#include "arch_host.h"
#include "irq_host.h"
#include "timer_host.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <arch/acpi_irq.h>
#include <arch/aia.h>
#include <arch/apic.h>
#include <arch/fdt_irq.h>
#include <arch/plic.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <ktl/span.h>
#include <ktl/string_view.h>
#include <lib/acpi_lite/acpi_lite.h>
#include <lib/acpi_lite/structures.h>
#include <lib/devicetree/devicetree.h>
#include <lume/cpu_local.h>
#include <lume/irq.h>
#include <lume/irq_controller.h>
#include <lume/klog.h>
#include <lume/task.h>
#include <lume/timer.h>

extern atomic_cpu_set g_online_cpus;

struct runqueue
{
  uint64_t dummy = 0;
};
struct tlb_shootdown_slot
{
  uint64_t dummy = 0;
};
struct cpu_asid_state
{
  uint64_t dummy = 0;
};
struct per_cpu_slab_cache
{
  uint64_t dummy = 0;
};

namespace
{

constexpr size_t TEST_CPUS = (MAX_CPUS >= 4) ? 4 : MAX_CPUS;

void
check (bool cond, const char *msg)
{
  if (!cond)
    {
      fprintf (stderr, "PLATFORM TEST FAILED: %s\n", msg);
      exit (1);
    }
}

struct cpu_bundle
{
  task_struct task{};
  timer_queue tq{};
  runqueue rq{};
  tlb_shootdown_slot tlb{};
  cpu_asid_state asid{};
  per_cpu_slab_cache slab{};
};

ktl::array<cpu_bundle, TEST_CPUS> g_bundles{};

void
init_test_cpus ()
{
  cpu_init_boot ();
  for (size_t i = 0; i < TEST_CPUS; ++i)
    {
      g_bundles[i].task.preempt_count = 0;
      g_bundles[i].task.curr_cpu.store (static_cast<cpu_id_t> (i),
                                        ktl::memory_order_release);
      timer_init_queue (&g_bundles[i].tq, static_cast<cpu_id_t> (i));

      const cpu_subsystems subs{
        .idle_task = &g_bundles[i].task,
        .rq = &g_bundles[i].rq,
        .tlb_slot = &g_bundles[i].tlb,
        .timer_q = &g_bundles[i].tq,
        .asid_state = &g_bundles[i].asid,
        .slab_cache = &g_bundles[i].slab,
      };
      cpu_local *cpu = (i == 0) ? cpu_by_id (0) : cpu_register_ap (subs);
      check (cpu != nullptr, "cpu registration succeeded");
      if (i == 0)
        {
          cpu_publish_registered (cpu, subs);
        }
      cpu->current_task.store (&g_bundles[i].task, ktl::memory_order_release);
      if (i == 0)
        {
          cpu->state.store (cpu_state::ONLINE, ktl::memory_order_release);
          g_online_cpus.set_bit (0, ktl::memory_order_seq_cst);
        }
    }
  arch_set_cur_cpu (cpu_by_id (0));
  host_enable_irqs ();
}

// =========================================================================
// Mock hardware state observed by platform init drivers
// =========================================================================

struct mock_x86_state
{
  uint32_t pic_disable_calls = 0;
  uint32_t lapic_init_early_calls = 0;
  uint32_t lapic_init_cpu_calls = 0;
  uintptr_t lapic_vaddr = 0;
  uint32_t apic_id_count = 0;
  ktl::array<uint32_t, MAX_CPUS> apic_ids{};
  uint32_t ioapic_count = 0;
  ktl::array<uintptr_t, 8> ioapic_vaddrs{};
  ktl::array<uint32_t, 8> ioapic_gsi_bases{};
  uint32_t msi_init_calls = 0;
  uint32_t msi_base = 0;
  uint32_t msi_count = 0;
};

mock_x86_state g_x86_mock{};

struct mock_riscv_state
{
  uint32_t hart_reg_count = 0;
  ktl::array<uint64_t, MAX_CPUS> hart_ids{};
  void (*ext_handler) () noexcept = nullptr;

  uint32_t plic_init_calls = 0;
  uintptr_t plic_vaddr = 0;
  uint32_t plic_num_irqs = 0;
  ktl::array<uint32_t, MAX_CPUS> plic_ctx{};

  uint32_t imsic_init_calls = 0;
  uint32_t imsic_num_ids = 0;
  uint32_t imsic_base_irq = 0;
  ktl::array<uint32_t, MAX_CPUS> imsic_hart_idx{};
  ktl::array<uintptr_t, MAX_CPUS> imsic_vaddr{};
  ktl::array<uint64_t, MAX_CPUS> imsic_paddr{};
  ktl::array<bool, MAX_CPUS> imsic_cpu_valid{};

  uint32_t next_eiid = 10;
  uint32_t alloc_eiid_calls = 0;
  uint32_t free_eiid_calls = 0;
  uint32_t retarget_eiid_calls = 0;
  uint32_t last_alloc_global_irq = 0;
  cpu_id_t last_alloc_cpu = 0;
  cpu_id_t last_retarget_cpu = 0;
};

mock_riscv_state g_rv_mock{};

// =========================================================================
// Mock ACPI parser returning a caller-provided binary MADT buffer
// =========================================================================

class mock_acpi_parser final : public acpi_lite::acpi_parser_interface
{
public:
  explicit mock_acpi_parser (const acpi_lite::acpi_sdt_header *madt) noexcept
      : m_madt (madt)
  {
  }

  [[nodiscard]] size_t
  num_tables () const override
  {
    return (m_madt != nullptr) ? 1 : 0;
  }

  [[nodiscard]] const acpi_lite::acpi_sdt_header *
  get_table_at_index (size_t index) const override
  {
    return (index == 0) ? m_madt : nullptr;
  }

private:
  const acpi_lite::acpi_sdt_header *m_madt = nullptr;
};

// =========================================================================
// Minimal spec-compliant Flattened Devicetree (FDT v17) binary builder
// =========================================================================

class fdt_builder
{
public:
  static constexpr uint32_t FDT_MAGIC = 0xd00dfeed;
  static constexpr uint32_t FDT_BEGIN_NODE = 1;
  static constexpr uint32_t FDT_END_NODE = 2;
  static constexpr uint32_t FDT_PROP = 3;
  static constexpr uint32_t FDT_END = 9;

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

  void
  end_node ()
  {
    push_struct_be32 (FDT_END_NODE);
  }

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

  void
  prop_empty (ktl::string_view name)
  {
    prop_bytes (name, {});
  }

  [[nodiscard]] ktl::span<const uint8_t>
  finish ()
  {
    push_struct_be32 (FDT_END);

    constexpr uint32_t hdr_size = 40;
    constexpr uint32_t rsvmap_size = 16; // terminating (0, 0) entry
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

// =========================================================================
// Suite 1: x86-64 ACPI MADT binary parser + ISA overrides + init wiring
// =========================================================================

void
test_x86_acpi_madt ()
{
  ktl::array<uint8_t, 512> buf{};
  size_t pos = 0;

  auto append = [&buf, &pos] (const auto &entry)
    {
      check (pos + sizeof (entry) <= buf.size (), "MADT buffer fits");
      memcpy (buf.data () + pos, &entry, sizeof (entry));
      pos += sizeof (entry);
    };

  acpi_lite::acpi_madt_table hdr{};
  hdr.header.sig = acpi_lite::acpi_madt_table::SIGNATURE;
  hdr.local_int_controller_address = 0xfee00000u;
  hdr.flags = acpi_lite::ACPI_MADT_TABLE_FLAG_PCAT_COMPAT;
  append (hdr);

  // Type 5: 64-bit LAPIC address override.
  acpi_lite::acpi_madt_local_apic_addr_override_entry lapic_ov{};
  lapic_ov.header.type = acpi_lite::ACPI_MADT_TYPE_LOCAL_APIC_ADDR_OVERRIDE;
  lapic_ov.header.length = sizeof (lapic_ov);
  lapic_ov.local_apic_address = 0x00000001fee00000ULL;
  append (lapic_ov);

  // Type 0: 2 enabled Local APICs + 1 disabled Local APIC (must be skipped).
  acpi_lite::acpi_madt_local_apic_entry cpu0{};
  cpu0.header.type = acpi_lite::ACPI_MADT_TYPE_LOCAL_APIC;
  cpu0.header.length = sizeof (cpu0);
  cpu0.processor_id = 0;
  cpu0.apic_id = 0;
  cpu0.flags = acpi_lite::ACPI_MADT_FLAG_ENABLED;
  append (cpu0);

  acpi_lite::acpi_madt_local_apic_entry cpu_off{};
  cpu_off.header.type = acpi_lite::ACPI_MADT_TYPE_LOCAL_APIC;
  cpu_off.header.length = sizeof (cpu_off);
  cpu_off.processor_id = 1;
  cpu_off.apic_id = 99;
  cpu_off.flags = 0;
  append (cpu_off);

  acpi_lite::acpi_madt_local_apic_entry cpu1{};
  cpu1.header.type = acpi_lite::ACPI_MADT_TYPE_LOCAL_APIC;
  cpu1.header.length = sizeof (cpu1);
  cpu1.processor_id = 2;
  cpu1.apic_id = 4;
  cpu1.flags = acpi_lite::ACPI_MADT_FLAG_ENABLED;
  append (cpu1);

  // Type 9: enabled Local x2APIC (ID > 255).
  acpi_lite::acpi_madt_local_x2apic_entry x2cpu{};
  x2cpu.header.type = acpi_lite::ACPI_MADT_TYPE_LOCAL_X2APIC;
  x2cpu.header.length = sizeof (x2cpu);
  x2cpu.x2apic_id = 300;
  x2cpu.flags = acpi_lite::ACPI_MADT_FLAG_ENABLED;
  x2cpu.acpi_processor_uid = 3;
  append (x2cpu);

  // Type 1: two IOAPICs (GSI 0 and GSI 24).
  acpi_lite::acpi_madt_io_apic_entry io0{};
  io0.header.type = acpi_lite::ACPI_MADT_TYPE_IO_APIC;
  io0.header.length = sizeof (io0);
  io0.io_apic_id = 0;
  io0.io_apic_address = 0xfec00000u;
  io0.global_system_interrupt_base = 0;
  append (io0);

  acpi_lite::acpi_madt_io_apic_entry io1{};
  io1.header.type = acpi_lite::ACPI_MADT_TYPE_IO_APIC;
  io1.header.length = sizeof (io1);
  io1.io_apic_id = 1;
  io1.io_apic_address = 0xfec01000u;
  io1.global_system_interrupt_base = 24;
  append (io1);

  // Type 2: ISA overrides: IRQ 0 -> GSI 2 (conforms = Edge/High),
  // IRQ 9 -> GSI 9 (Level/Low, typical ACPI SCI).
  acpi_lite::acpi_madt_int_source_override_entry ov0{};
  ov0.header.type = acpi_lite::ACPI_MADT_TYPE_INT_SOURCE_OVERRIDE;
  ov0.header.length = sizeof (ov0);
  ov0.bus = 0;
  ov0.source = 0;
  ov0.global_sys_interrupt = 2;
  ov0.flags = acpi_lite::ACPI_MADT_FLAG_POLARITY_CONFORMS
              | acpi_lite::ACPI_MADT_FLAG_TRIGGER_CONFORMS;
  append (ov0);

  acpi_lite::acpi_madt_int_source_override_entry ov9{};
  ov9.header.type = acpi_lite::ACPI_MADT_TYPE_INT_SOURCE_OVERRIDE;
  ov9.header.length = sizeof (ov9);
  ov9.bus = 0;
  ov9.source = 9;
  ov9.global_sys_interrupt = 9;
  ov9.flags = acpi_lite::ACPI_MADT_FLAG_POLARITY_LOW
              | acpi_lite::ACPI_MADT_FLAG_TRIGGER_LEVEL;
  append (ov9);

  // Patch final MADT length and valid ACPI byte checksum.
  const uint32_t total_len = static_cast<uint32_t> (pos);
  memcpy (buf.data () + offsetof (acpi_lite::acpi_sdt_header, length),
          &total_len, sizeof (total_len));
  buf[offsetof (acpi_lite::acpi_sdt_header, checksum)]
      = acpi_lite::acpi_checksum (buf.data (), total_len);

  const auto *sdt
      = reinterpret_cast<const acpi_lite::acpi_sdt_header *> (buf.data ());
  const mock_acpi_parser parser (sdt);

  const auto res = x86_madt_parse (parser);
  check (res.is_ok (), "x86_madt_parse succeeds on valid binary MADT");
  const x86_madt_irq_info &info = res.value ();

  check (info.has_legacy_pic, "MADT PCAT_COMPAT detected");
  check (info.lapic_mmio_paddr == 0x00000001fee00000ULL,
         "MADT Type 5 64-bit LAPIC address override applied");
  check (info.cpu_count == (MAX_CPUS >= 3 ? 3 : MAX_CPUS),
         "MADT enabled Local APIC + x2APIC count matches");
  check (info.cpu_apic_ids[0] == 0, "CPU 0 APIC ID == 0");
  if constexpr (MAX_CPUS >= 3)
    {
      check (info.cpu_apic_ids[1] == 4,
             "CPU 1 APIC ID == 4 (disabled skipped)");
      check (info.cpu_apic_ids[2] == 300, "CPU 2 x2APIC ID == 300");
    }
  check (info.ioapic_count == 2, "MADT found 2 IOAPICs");
  check (info.ioapics[0].mmio_paddr == 0xfec00000u
             && info.ioapics[0].gsi_base == 0,
         "IOAPIC 0 fields match");
  check (info.ioapics[1].mmio_paddr == 0xfec01000u
             && info.ioapics[1].gsi_base == 24,
         "IOAPIC 1 fields match");

  const auto r0 = x86_isa_irq_to_gsi (info, 0);
  check (r0.gsi == 2 && r0.trigger == irq_trigger_mode::EDGE
             && r0.polarity == irq_polarity::HIGH,
         "ISA IRQ 0 -> GSI 2 Edge/High");
  const auto r9 = x86_isa_irq_to_gsi (info, 9);
  check (r9.gsi == 9 && r9.trigger == irq_trigger_mode::LEVEL
             && r9.polarity == irq_polarity::LOW,
         "ISA IRQ 9 -> GSI 9 Level/Low");
  const auto r4 = x86_isa_irq_to_gsi (info, 4);
  check (r4.gsi == 4 && r4.trigger == irq_trigger_mode::EDGE
             && r4.polarity == irq_polarity::HIGH,
         "Non-overridden ISA IRQ 4 identity Edge/High");

  // End-to-end x86_madt_init_irqs wiring check (backed by host_pic for
  // irq_configure verification).
  host_pic ioapic_sim{};
  check (host_pic_init (&ioapic_sim, "sim-ioapic", 0, 48) == LX_OK,
         "register sim-ioapic for ISA override verification");

  g_x86_mock = {};
  const lx_status_t st = x86_madt_init_irqs (
      parser, [] (uint64_t pa) noexcept -> uintptr_t
        { return static_cast<uintptr_t> (pa + 0x1000ULL); }, false, true,
      100'000'000ULL, 64, 32);
  check (st == LX_OK, "x86_madt_init_irqs succeeds");
  check (g_x86_mock.pic_disable_calls == 1, "8259A PIC disabled once");
  check (g_x86_mock.lapic_init_early_calls == 1
             && g_x86_mock.lapic_init_cpu_calls == 1,
         "LAPIC initialized");
  check (g_x86_mock.ioapic_count == 2, "both IOAPICs registered");
  check (g_x86_mock.msi_init_calls == 1 && g_x86_mock.msi_base == 64
             && g_x86_mock.msi_count == 32,
         "LAPIC MSI domain registered");
  check (ioapic_sim.lines[9].trigger.load (ktl::memory_order_acquire)
             == static_cast<uint8_t> (irq_trigger_mode::LEVEL),
         "ISA override applied LEVEL to GSI 9");
  check (ioapic_sim.lines[9].polarity.load (ktl::memory_order_acquire)
             == static_cast<uint8_t> (irq_polarity::LOW),
         "ISA override applied LOW polarity to GSI 9");
  check (x86_lookup_isa_irq (0).gsi == 2, "x86_lookup_isa_irq returns GSI 2");

  host_pic_teardown (&ioapic_sim);

  // Reserved polarity encoding (0b10) must fail with LX_ERR_IO_DATA_INTEGRITY.
  {
    ktl::array<uint8_t, 128> bad_buf{};
    size_t bpos = 0;
    auto bappend = [&bad_buf, &bpos] (const auto &e)
      {
        memcpy (bad_buf.data () + bpos, &e, sizeof (e));
        bpos += sizeof (e);
      };
    bappend (hdr);
    acpi_lite::acpi_madt_int_source_override_entry bad_ov{};
    bad_ov.header.type = acpi_lite::ACPI_MADT_TYPE_INT_SOURCE_OVERRIDE;
    bad_ov.header.length = sizeof (bad_ov);
    bad_ov.bus = 0;
    bad_ov.source = 5;
    bad_ov.global_sys_interrupt = 5;
    bad_ov.flags = 0b0010u; // Reserved polarity
    bappend (bad_ov);
    const uint32_t blen = static_cast<uint32_t> (bpos);
    memcpy (bad_buf.data () + offsetof (acpi_lite::acpi_sdt_header, length),
            &blen, sizeof (blen));
    bad_buf[offsetof (acpi_lite::acpi_sdt_header, checksum)]
        = acpi_lite::acpi_checksum (bad_buf.data (), blen);
    const mock_acpi_parser bad_parser (
        reinterpret_cast<const acpi_lite::acpi_sdt_header *> (
            bad_buf.data ()));
    const auto bad_res = x86_madt_parse (bad_parser);
    check (bad_res.is_error ()
               && bad_res.error_value () == LX_ERR_IO_DATA_INTEGRITY,
           "reserved MADT polarity rejected with IO_DATA_INTEGRITY");
  }
}

// =========================================================================
// Suite 2: RISC-V64 FDT binary parser (PLIC, AIA IMSIC+APLIC MSI, APLIC Direct)
// =========================================================================

void
add_riscv_cpus (fdt_builder &b, uint32_t hart0, uint32_t ph0, uint32_t hart1,
                uint32_t ph1)
{
  b.begin_node ("cpus");
  b.prop_u32 ("#address-cells", 1);
  b.prop_u32 ("#size-cells", 0);

  b.begin_node ("cpu@0");
  b.prop_string ("device_type", "cpu");
  b.prop_u32 ("reg", hart0);
  b.begin_node ("interrupt-controller");
  b.prop_string ("compatible", "riscv,cpu-intc");
  b.prop_u32 ("#interrupt-cells", 1);
  b.prop_empty ("interrupt-controller");
  b.prop_u32 ("phandle", ph0);
  b.end_node ();
  b.end_node ();

  b.begin_node ("cpu@1");
  b.prop_string ("device_type", "cpu");
  b.prop_u32 ("reg", hart1);
  b.begin_node ("interrupt-controller");
  b.prop_string ("compatible", "riscv,cpu-intc");
  b.prop_u32 ("#interrupt-cells", 1);
  b.prop_empty ("interrupt-controller");
  b.prop_u32 ("phandle", ph1);
  b.end_node ();
  b.end_node ();

  b.end_node ();
}

void
test_riscv_fdt_plic_and_aia ()
{
  // 2a. Legacy PLIC FDT (QEMU virt layout).
  {
    fdt_builder b{};
    b.begin_node ("");
    b.prop_u32 ("#address-cells", 2);
    b.prop_u32 ("#size-cells", 2);
    add_riscv_cpus (b, 0, 10, 1, 11);

    b.begin_node ("soc");
    b.prop_u32 ("#address-cells", 2);
    b.prop_u32 ("#size-cells", 2);
    b.prop_empty ("ranges");
    b.begin_node ("plic@c000000");
    b.prop_string ("compatible", "sifive,plic-1.0.0");
    b.prop_u64_pair ("reg", 0x0c000000ULL, 0x00600000ULL);
    b.prop_u32 ("riscv,ndev", 96);
    const ktl::array<uint32_t, 8> plic_ext{ 10, 11, 10, 9, 11, 11, 11, 9 };
    b.prop_u32_list ("interrupts-extended", plic_ext);
    b.end_node ();
    b.end_node ();
    b.end_node ();

    const auto blob = b.finish ();
    const devicetree::devicetree dt (blob);
    const auto res = riscv_fdt_parse_irqs (dt);
    check (res.is_ok (), "FDT PLIC parse succeeds");
    const riscv_fdt_irq_info &info = res.value ();
    check (info.cpu_count == (MAX_CPUS >= 2 ? 2 : 1), "PLIC FDT cpu_count");
    check (info.plic.present && !info.imsic.present && !info.aplic.present,
           "PLIC present, AIA absent");
    check (info.plic.mmio_paddr == 0x0c000000ULL
               && info.plic.num_sources == 96,
           "PLIC reg & ndev match");
    check (info.plic.cpu_s_context_valid[0]
               && info.plic.cpu_s_contexts[0] == 1,
           "PLIC cpu 0 S-mode context == 1");
    if constexpr (MAX_CPUS >= 2)
      {
        check (info.plic.cpu_s_context_valid[1]
                   && info.plic.cpu_s_contexts[1] == 3,
               "PLIC cpu 1 S-mode context == 3");
      }

    g_rv_mock = {};
    const lx_status_t st = riscv_fdt_init_irqs (
        dt, [] (uint64_t pa) noexcept { return static_cast<uintptr_t> (pa); },
        0);
    check (st == LX_OK, "riscv_fdt_init_irqs (PLIC) succeeds");
    check (g_rv_mock.plic_init_calls == 1 && g_rv_mock.plic_num_irqs == 97,
           "PLIC initialized with 97 irqs (sources 0..96)");
    check (g_rv_mock.imsic_init_calls == 0, "IMSIC not called for PLIC DTB");
  }

  // 2b. AIA IMSIC + APLIC (MSI mode) with BOTH M-mode and S-mode nodes present.
  {
    fdt_builder b{};
    b.begin_node ("");
    b.prop_u32 ("#address-cells", 2);
    b.prop_u32 ("#size-cells", 2);
    add_riscv_cpus (b, 0, 10, 2, 11);

    b.begin_node ("soc");
    b.prop_u32 ("#address-cells", 2);
    b.prop_u32 ("#size-cells", 2);
    b.prop_empty ("ranges");

    // M-mode IMSIC (MEXT=11): MUST be ignored!
    b.begin_node ("imsics@24000000");
    b.prop_string ("compatible", "riscv,imsics");
    b.prop_u64_pair ("reg", 0x24000000ULL, 0x2000ULL);
    b.prop_u32 ("riscv,num-ids", 255);
    b.prop_u32 ("phandle", 20);
    const ktl::array<uint32_t, 4> m_imsic_ext{ 10, 11, 11, 11 };
    b.prop_u32_list ("interrupts-extended", m_imsic_ext);
    b.end_node ();

    // S-mode IMSIC (SEXT=9, guest-index-bits=1 => 8 KiB stride): MUST be chosen!
    b.begin_node ("imsics@28000000");
    b.prop_string ("compatible", "riscv,imsics");
    b.prop_u64_pair ("reg", 0x28000000ULL, 0x4000ULL);
    b.prop_u32 ("riscv,num-ids", 255);
    b.prop_u32 ("riscv,guest-index-bits", 1);
    b.prop_u32 ("phandle", 21);
    const ktl::array<uint32_t, 4> s_imsic_ext{ 10, 9, 11, 9 };
    b.prop_u32_list ("interrupts-extended", s_imsic_ext);
    b.end_node ();

    // M-mode APLIC (has riscv,children & M-mode msi-parent): MUST be ignored!
    b.begin_node ("aplic@c000000");
    b.prop_string ("compatible", "riscv,aplic");
    b.prop_u64_pair ("reg", 0x0c000000ULL, 0x8000ULL);
    b.prop_u32 ("riscv,num-sources", 96);
    b.prop_u32 ("riscv,children", 31);
    b.prop_u32 ("msi-parent", 20);
    b.end_node ();

    // S-mode APLIC (msi-parent points to S-mode IMSIC phandle 21).
    b.begin_node ("aplic@d000000");
    b.prop_string ("compatible", "riscv,aplic");
    b.prop_u64_pair ("reg", 0x0d000000ULL, 0x8000ULL);
    b.prop_u32 ("riscv,num-sources", 96);
    b.prop_u32 ("msi-parent", 21);
    b.prop_u32 ("phandle", 31);
    b.end_node ();

    b.end_node ();
    b.end_node ();

    const auto blob = b.finish ();
    const devicetree::devicetree dt (blob);
    const auto res = riscv_fdt_parse_irqs (dt);
    check (res.is_ok (), "FDT AIA IMSIC+APLIC parse succeeds");
    const riscv_fdt_irq_info &info = res.value ();
    check (info.imsic.present && info.aplic.present,
           "both S-mode IMSIC and S-mode APLIC discovered");
    check (info.imsic.phandle == 21 && info.imsic.num_ids == 255
               && info.imsic.guest_index_bits == 1,
           "S-mode IMSIC metadata matches");
    check (info.imsic.cpu_file_valid[0]
               && info.imsic.cpu_file_paddr[0] == 0x28000000ULL
               && info.imsic.cpu_hart_index[0] == 0,
           "IMSIC cpu 0 file address & hart index match");
    if constexpr (MAX_CPUS >= 2)
      {
        check (info.cpus[1].hart_id == 2, "CPU 1 hart_id == 2");
        check (
            info.imsic.cpu_file_valid[1]
                && info.imsic.cpu_file_paddr[1] == 0x28002000ULL
                && info.imsic.cpu_hart_index[1] == 1,
            "IMSIC cpu 1 file address reflects 8 KiB guest-index-bits stride");
      }
    check (info.aplic.mode == aplic_delivery_mode::MSI
               && info.aplic.mmio_paddr == 0x0d000000ULL
               && info.aplic.num_sources == 96,
           "S-mode APLIC MSI metadata matches");
  }

  // 2c. AIA APLIC Direct mode (DM=0, no IMSIC).
  {
    fdt_builder b{};
    b.begin_node ("");
    b.prop_u32 ("#address-cells", 2);
    b.prop_u32 ("#size-cells", 2);
    add_riscv_cpus (b, 0, 10, 1, 11);

    b.begin_node ("soc");
    b.prop_u32 ("#address-cells", 2);
    b.prop_u32 ("#size-cells", 2);
    b.prop_empty ("ranges");
    b.begin_node ("aplic@d000000");
    b.prop_string ("compatible", "riscv,aplic");
    b.prop_u64_pair ("reg", 0x0d000000ULL, 0x8000ULL);
    b.prop_u32 ("riscv,num-sources", 64);
    const ktl::array<uint32_t, 4> direct_ext{ 10, 9, 11, 9 };
    b.prop_u32_list ("interrupts-extended", direct_ext);
    b.end_node ();
    b.end_node ();
    b.end_node ();

    const auto blob = b.finish ();
    const devicetree::devicetree dt (blob);
    const auto res = riscv_fdt_parse_irqs (dt);
    check (res.is_ok (), "FDT APLIC Direct parse succeeds");
    const riscv_fdt_irq_info &info = res.value ();
    check (!info.imsic.present && info.aplic.present
               && info.aplic.mode == aplic_delivery_mode::DIRECT,
           "APLIC Direct mode discovered");
    check (info.aplic.cpu_idc_valid[0] && info.aplic.cpu_idc[0] == 0,
           "APLIC Direct cpu 0 IDC == 0");
    if constexpr (MAX_CPUS >= 2)
      {
        check (info.aplic.cpu_idc_valid[1] && info.aplic.cpu_idc[1] == 1,
               "APLIC Direct cpu 1 IDC == 1");
      }
  }
}

// =========================================================================
// Suite 3: Real arch/riscv/kernel/aplic.cc MMIO register-level simulation
// =========================================================================

void
test_riscv_aplic_mmio_driver ()
{
  alignas (4096) ktl::array<uint32_t, 8192> mmio_buf{};
  const uintptr_t base_va = reinterpret_cast<uintptr_t> (mmio_buf.data ());

  auto reg32 = [&mmio_buf] (uint32_t off) -> uint32_t &
    { return mmio_buf[off / 4u]; };

  // 3a. Direct delivery mode (DM=0).
  g_rv_mock = {};
  mmio_buf.fill (0);
  aplic_register_cpu_idc (0, 0);
  if constexpr (TEST_CPUS >= 2)
    {
      aplic_register_cpu_idc (1, 1);
    }

  check (aplic_init (base_va, 32, 0, aplic_delivery_mode::DIRECT) == LX_OK,
         "aplic_init (DIRECT) succeeds");
  check (g_rv_mock.ext_handler == &aplic_handle_irq,
         "aplic_init (DIRECT) installed aplic_handle_irq as SEXT handler");

  // domaincfg: IE=1 (bit 8), DM=0 (bit 2), BE=0 (bit 0).
  check (reg32 (0x0000) == (1u << 8), "APLIC Direct domaincfg == IE=1, DM=0");

  // Per-CPU IDC init on CPU 0.
  {
    const arch_irq_state_t f = arch_irq_save ();
    irq_init_controllers_percpu ();
    arch_irq_restore (f);
  }
  check (reg32 (0x4000) == 1u, "IDC 0 idelivery == 1");
  check (reg32 (0x4004) == 0u, "IDC 0 iforce == 0");
  check (reg32 (0x4008) == 0u, "IDC 0 ithreshold == 0");

  // Configure source 5 as LEVEL / LOW (SM=7) and register HARD_IRQ_DIRECT.
  check (irq_configure (5, irq_trigger_mode::LEVEL, irq_polarity::LOW)
             == LX_OK,
         "configure APLIC source 5 LEVEL/LOW");

  ktl::atomic<uint32_t> fired{ 0 };
  irq_action act5{};
  act5.name = "aplic-direct-5";
  act5.handler = [&fired] (uint32_t irq) noexcept
    {
      if (irq == 5)
        {
          fired.fetch_add (1, ktl::memory_order_release);
        }
      return irq_return::HANDLED;
    };
  check (irq_register (5, &act5, irq_mode::HARD_IRQ_DIRECT) == LX_OK,
         "register APLIC direct source 5");
  check (reg32 (4u * 5u) == 7u, "sourcecfg[5].SM == LEVEL0 (7)");
  check (reg32 (0x1edc) == 5u, "setienum wrote source 5");
  check (reg32 (0x3000 + 4u * 5u) == 1u,
         "target[5] direct hart_index=0 iprio=1");

  // Reconfigure active line to EDGE/HIGH (SM=4) and verify live register update.
  check (irq_configure (5, irq_trigger_mode::EDGE, irq_polarity::HIGH)
             == LX_OK,
         "reconfigure active APLIC source 5 EDGE/HIGH");
  check (reg32 (4u * 5u) == 4u, "sourcecfg[5].SM == EDGE1 (4)");

  // Change affinity to CPU 1 when available and verify target[5].hart_index.
  if constexpr (TEST_CPUS >= 2)
    {
      check (irq_set_affinity (5, cpu_set::single (1)) == LX_OK,
             "set_affinity APLIC source 5 -> cpu 1");
      check (reg32 (0x3000 + 4u * 5u) == ((1u << 18) | 1u),
             "target[5] updated to hart_index=1 iprio=1");
    }

  // Mask source 5 -> clrienum == 5.
  check (irq_get_desc (5)->controller->mask (5) == LX_OK,
         "mask APLIC source 5");
  check (reg32 (0x1fdc) == 5u, "clrienum wrote source 5");

  // Simulate claimi returning source 5 (bits [25:16] = 5, iprio = 1), then 0.
  {
    const arch_irq_state_t f = arch_irq_save ();
    irq_enter ();
    // Preload claimi; the handler clears it to simulate hardware auto-clear.
    reg32 (0x401c) = (5u << 16) | 1u;
    // Swap action handler temporarily to clear mock claimi register on dispatch.
    act5.handler = [&fired, &reg32] (uint32_t irq) noexcept
      {
        reg32 (0x401c) = 0;
        if (irq == 5)
          {
            fired.fetch_add (1, ktl::memory_order_release);
          }
        return irq_return::HANDLED;
      };
    aplic_handle_irq ();
    irq_exit (false);
    arch_irq_restore (f);
  }
  check (fired.load (ktl::memory_order_acquire) == 1,
         "aplic_handle_irq claimed and dispatched source 5");

  check (irq_unregister (5, &act5) == LX_OK, "unregister APLIC source 5");
  check (reg32 (4u * 5u) == 0u,
         "disable_line reset sourcecfg[5].SM == INACTIVE (0)");

  // Tear down Direct-mode APLIC before testing MSI mode (DM=1).
  irq_unregister_controller (irq_get_desc (0)->controller);

  // 3b. MSI delivery mode (DM=1, forwarding wired sources to IMSIC EIIDs).
  g_rv_mock = {};
  g_rv_mock.imsic_cpu_valid[0] = true;
  g_rv_mock.imsic_hart_idx[0] = 3;
  if constexpr (TEST_CPUS >= 2)
    {
      g_rv_mock.imsic_cpu_valid[1] = true;
      g_rv_mock.imsic_hart_idx[1] = 7;
    }

  mmio_buf.fill (0);
  check (aplic_init (base_va, 32, 0, aplic_delivery_mode::MSI) == LX_OK,
         "aplic_init (MSI) succeeds");
  check (g_rv_mock.ext_handler == nullptr,
         "aplic_init (MSI) does NOT overwrite IMSIC SEXT handler");
  // domaincfg: IE=1 (bit 8), DM=1 (bit 2), BE=0.
  check (reg32 (0x0000) == ((1u << 8) | (1u << 2)),
         "APLIC MSI domaincfg == IE=1, DM=1");

  irq_action act6{};
  act6.name = "aplic-msi-6";
  act6.handler = [] (uint32_t) noexcept { return irq_return::HANDLED; };
  check (irq_register (6, &act6, irq_mode::HARD_IRQ_DIRECT) == LX_OK,
         "register APLIC MSI source 6");
  check (g_rv_mock.alloc_eiid_calls == 1
             && g_rv_mock.last_alloc_global_irq == 6,
         "APLIC MSI allocated IMSIC EIID bound to global IRQ 6");
  check (reg32 (0x3000 + 4u * 6u) == ((3u << 18) | 10u),
         "target[6] MSI programmed hart_index=3 guest=0 eiid=10");
  check (reg32 (0x1edc) == 6u, "APLIC MSI wrote setienum 6");

  if constexpr (TEST_CPUS >= 2)
    {
      check (irq_set_affinity (6, cpu_set::single (1)) == LX_OK,
             "APLIC MSI retarget source 6 -> cpu 1");
      check (g_rv_mock.retarget_eiid_calls == 1
                 && g_rv_mock.last_retarget_cpu == 1,
             "APLIC MSI called imsic_retarget_source_eiid");
      check (reg32 (0x3000 + 4u * 6u) == ((7u << 18) | 10u),
             "target[6] MSI updated to hart_index=7 eiid=10");
    }

  check (irq_unregister (6, &act6) == LX_OK, "unregister APLIC MSI source 6");
  check (g_rv_mock.free_eiid_calls == 1,
         "APLIC MSI released EIID back to IMSIC on disable_line");

  irq_unregister_controller (irq_get_desc (0)->controller);
}

} // namespace

// =========================================================================
// Mock hardware definitions linked by acpi_irq.cc, fdt_irq.cc, and aplic.cc
// =========================================================================

void
klog_printf (log_level, const char *, ...)
{
}

void
x86_pic8259_disable () noexcept
{
  g_x86_mock.pic_disable_calls++;
}

void
x86_register_apic_id (cpu_id_t cpu_id, uint32_t apic_id) noexcept
{
  if (cpu_id < MAX_CPUS)
    {
      g_x86_mock.apic_ids[cpu_id] = apic_id;
      g_x86_mock.apic_id_count++;
    }
}

uint32_t
x86_cpu_to_apic_id (cpu_id_t cpu_id) noexcept
{
  return (cpu_id < MAX_CPUS) ? g_x86_mock.apic_ids[cpu_id] : 0;
}

void
lapic_init_early (uintptr_t mmio_vaddr, bool, bool, uint64_t) noexcept
{
  g_x86_mock.lapic_init_early_calls++;
  g_x86_mock.lapic_vaddr = mmio_vaddr;
}

void
lapic_init_cpu () noexcept
{
  g_x86_mock.lapic_init_cpu_calls++;
}

void
lapic_shutdown_cpu () noexcept
{
}

void
lapic_eoi () noexcept
{
}

lx_status_t
lapic_msi_init (uint32_t base_global_irq, uint32_t max_irqs) noexcept
{
  g_x86_mock.msi_init_calls++;
  g_x86_mock.msi_base = base_global_irq;
  g_x86_mock.msi_count = max_irqs;
  return LX_OK;
}

lx_status_t
ioapic_register (uintptr_t mmio_vaddr, uint32_t gsi_base, uint32_t) noexcept
{
  if (g_x86_mock.ioapic_count < g_x86_mock.ioapic_vaddrs.size ())
    {
      g_x86_mock.ioapic_vaddrs[g_x86_mock.ioapic_count] = mmio_vaddr;
      g_x86_mock.ioapic_gsi_bases[g_x86_mock.ioapic_count] = gsi_base;
      g_x86_mock.ioapic_count++;
    }
  return LX_OK;
}

void
riscv_register_hart_id (cpu_id_t cpu_id, uint64_t hart_id) noexcept
{
  if (cpu_id < MAX_CPUS)
    {
      g_rv_mock.hart_ids[cpu_id] = hart_id;
      g_rv_mock.hart_reg_count++;
    }
}

uint64_t
riscv_cpu_to_hart_id (cpu_id_t cpu_id) noexcept
{
  return (cpu_id < MAX_CPUS) ? g_rv_mock.hart_ids[cpu_id] : 0;
}

void
riscv_register_external_irq_handler (void (*handler) () noexcept) noexcept
{
  g_rv_mock.ext_handler = handler;
}

void
plic_register_cpu_context (cpu_id_t cpu_id, uint32_t s_context_id) noexcept
{
  if (cpu_id < MAX_CPUS)
    {
      g_rv_mock.plic_ctx[cpu_id] = s_context_id;
    }
}

lx_status_t
plic_init (uintptr_t mmio_vaddr, uint32_t num_irqs, uint32_t) noexcept
{
  g_rv_mock.plic_init_calls++;
  g_rv_mock.plic_vaddr = mmio_vaddr;
  g_rv_mock.plic_num_irqs = num_irqs;
  return LX_OK;
}

void
imsic_register_cpu_file (cpu_id_t cpu_id, uint32_t hart_index,
                         uintptr_t mmio_vaddr, uint64_t mmio_paddr) noexcept
{
  if (cpu_id < MAX_CPUS)
    {
      g_rv_mock.imsic_hart_idx[cpu_id] = hart_index;
      g_rv_mock.imsic_vaddr[cpu_id] = mmio_vaddr;
      g_rv_mock.imsic_paddr[cpu_id] = mmio_paddr;
      g_rv_mock.imsic_cpu_valid[cpu_id] = true;
    }
}

lx_status_t
imsic_init (uint32_t num_ids, uint32_t base_global_irq) noexcept
{
  g_rv_mock.imsic_init_calls++;
  g_rv_mock.imsic_num_ids = num_ids;
  g_rv_mock.imsic_base_irq = base_global_irq;
  return LX_OK;
}

bool
imsic_is_active () noexcept
{
  return g_rv_mock.imsic_init_calls > 0;
}

void
imsic_send_ipi_cpu (cpu_id_t) noexcept
{
}

void
imsic_handle_irq () noexcept
{
}

lx::result<uint32_t>
imsic_alloc_source_eiid (uint32_t global_irq, cpu_id_t target_cpu) noexcept
{
  g_rv_mock.alloc_eiid_calls++;
  g_rv_mock.last_alloc_global_irq = global_irq;
  g_rv_mock.last_alloc_cpu = target_cpu;
  return lx::ok (g_rv_mock.next_eiid++);
}

void
imsic_free_source_eiid (uint32_t) noexcept
{
  g_rv_mock.free_eiid_calls++;
}

lx::result<uint32_t>
imsic_retarget_source_eiid (uint32_t, cpu_id_t new_target_cpu) noexcept
{
  if (new_target_cpu >= MAX_CPUS || !g_rv_mock.imsic_cpu_valid[new_target_cpu])
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }
  g_rv_mock.retarget_eiid_calls++;
  g_rv_mock.last_retarget_cpu = new_target_cpu;
  return lx::ok (g_rv_mock.imsic_hart_idx[new_target_cpu]);
}

lx::result<uint32_t>
imsic_cpu_hart_index (cpu_id_t cpu_id) noexcept
{
  if (cpu_id >= MAX_CPUS || !g_rv_mock.imsic_cpu_valid[cpu_id])
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }
  return lx::ok (g_rv_mock.imsic_hart_idx[cpu_id]);
}

int
main ()
{
  init_test_cpus ();
  test_x86_acpi_madt ();
  test_riscv_fdt_plic_and_aia ();
  test_riscv_aplic_mmio_driver ();

  printf ("test_irq_platform (MAX_CPUS=%zu, TEST_CPUS=%zu): ALL PASS\n",
          MAX_CPUS, TEST_CPUS);
  return 0;
}
