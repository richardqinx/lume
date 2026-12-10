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
// RISC-V64 AIA v1.0 S-mode IMSIC driver: per-hart interrupt files, lock-free
// MMIO IPI delivery, remote-hart EIE synchronization, and MSI/MSI-X provider.

#include <arch/aia.h>

#include <arch/trap.h>
#include <ktl/array.h>
#include <ktl/atomic.h>
#include <lib/hwreg/bitfields.h>
#include <lib/hwreg/mmio.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>
#include <lume/ipi.h>
#include <lume/irq.h>
#include <lume/irq_controller.h>
#include <lume/spin_lock.h>
#include <lume/thread_annotations.h>

namespace
{

// Indirect interrupt-file register indices accessed via siselect (0x150) /
// sireg (0x151) per RISC-V AIA v1.0 §3.7.
constexpr uint64_t IMSIC_EIDELIVERY = 0x70;
constexpr uint64_t IMSIC_EITHRESHOLD = 0x72;
constexpr uint64_t IMSIC_EIE0 = 0xc0;

constexpr uint64_t IMSIC_EIDELIVERY_DISABLED = 0;
constexpr uint64_t IMSIC_EIDELIVERY_ENABLED = 1;
constexpr uint64_t IMSIC_EITHRESHOLD_ALLOW_ALL = 0;

constexpr uint32_t IMSIC_FIRST_DYNAMIC_EIID = 2;
constexpr uint32_t IMSIC_MAX_WORDS = (AIA_IMSIC_MAX_IDS + 64u) / 64u;
constexpr uint32_t IMSIC_SETEIPNUM_LE_OFF = 0x00;
constexpr uint32_t IMSIC_GLOBAL_IRQ_UNBOUND = UINT32_MAX;

class imsic_seteipnum_le_reg
    : public hwreg::register_base<imsic_seteipnum_le_reg, uint32_t>
{
public:
  DEF_FIELD (31, 0, eiid);

  static hwreg::register_addr<imsic_seteipnum_le_reg>
  get () noexcept
  {
    return { IMSIC_SETEIPNUM_LE_OFF };
  }
};

// Numeric CSR encodings (siselect=0x150, sireg=0x151, stopei=0x15c) ensure
// compilation without requiring -march=..._ssaia assembler flags.
inline void
imsic_csr_write (uint64_t iselect, uint64_t val) noexcept
{
  __asm__ __volatile__ ("csrw 0x150, %0\n\t"
                        "csrw 0x151, %1"
                        :
                        : "r"(iselect), "r"(val)
                        : "memory");
}

[[nodiscard]] inline uint64_t
imsic_csr_claim_stopei () noexcept
{
  uint64_t val = 0;
  __asm__ __volatile__ ("csrrw %0, 0x15c, zero" : "=r"(val) : : "memory");
  return val;
}

class imsic_controller final : public irq_controller
{
public:
  constexpr imsic_controller () noexcept = default;

  void
  register_cpu_file (cpu_id_t cpu_id, uint32_t hart_index,
                     uintptr_t mmio_vaddr, uint64_t mmio_paddr) noexcept
  {
    LX_ASSERT (cpu_id < MAX_CPUS);
    LX_ASSERT (mmio_vaddr != 0 && mmio_paddr != 0);
    m_cpu_hart_index[cpu_id] = hart_index;
    m_cpu_mmio_vaddr[cpu_id] = mmio_vaddr;
    m_cpu_mmio_paddr[cpu_id] = mmio_paddr;
    m_cpu_valid[cpu_id] = true;
  }

  [[nodiscard]] lx_status_t
  init (uint32_t num_ids, uint32_t base_global_irq) noexcept
  {
    if (num_ids < AIA_IMSIC_MIN_IDS || num_ids > AIA_IMSIC_MAX_IDS
        || ((num_ids + 1u) & 63u) != 0)
      {
        return LX_ERR_INVALID_ARGS;
      }

    {
      irq_spin_lock_guard guard (&m_lock);
      if (m_active.load (ktl::memory_order_relaxed))
        {
          return LX_ERR_ALREADY_EXISTS;
        }
      m_num_ids = num_ids;
      m_num_words = (num_ids + 1u) / 64u;
      for (uint32_t i = 0; i <= AIA_IMSIC_MAX_IDS; ++i)
        {
          m_eiid_used[i] = (i < IMSIC_FIRST_DYNAMIC_EIID);
          m_eiid_target_cpu[i] = 0;
          m_eiid_global_irq[i].store (IMSIC_GLOBAL_IRQ_UNBOUND,
                                      ktl::memory_order_relaxed);
        }
      for (cpu_id_t c = 0; c < MAX_CPUS; ++c)
        {
          for (uint32_t w = 0; w < IMSIC_MAX_WORDS; ++w)
            {
              const uint64_t init_mask
                  = (w == 0) ? (uint64_t{ 1 } << AIA_IMSIC_IPI_EIID) : 0;
              m_desired_eie[c][w].store (init_mask, ktl::memory_order_relaxed);
            }
          m_eie_dirty[c].store (true, ktl::memory_order_relaxed);
        }
    }

    set_domain ("riscv-imsic", base_global_irq, num_ids + 1u);
    const lx_status_t st = irq_register_controller (this);
    if (st != LX_OK)
      {
        return st;
      }

    m_active.store (true, ktl::memory_order_release);
    return LX_OK;
  }

  [[nodiscard]] bool
  is_active () const noexcept
  {
    return m_active.load (ktl::memory_order_acquire);
  }

  void
  send_ipi_cpu (cpu_id_t target_cpu) const noexcept
  {
    LX_DEBUG_ASSERT (target_cpu < MAX_CPUS && m_cpu_valid[target_cpu]);
    hwreg::register_mmio mmio (m_cpu_mmio_vaddr[target_cpu]);
    imsic_seteipnum_le_reg::get ()
        .from_value (0)
        .set_eiid (AIA_IMSIC_IPI_EIID)
        .write_to (&mmio);
  }

  void
  handle_irq () noexcept
  {
    LX_DEBUG_ASSERT (arch_irqs_disabled ());
    LX_DEBUG_ASSERT (in_hard_irq ());

    const cpu_id_t cid = cur_cpu ()->cpu_id;
    sync_local_eie_if_dirty (cid);

    while (true)
      {
        const uint64_t topei = imsic_csr_claim_stopei ();
        const uint32_t eiid = static_cast<uint32_t> (topei >> 16);
        if (eiid == 0)
          {
            break;
          }
        if (eiid == AIA_IMSIC_IPI_EIID)
          {
            sync_local_eie_if_dirty (cid);
            ipi_handle_local ();
            continue;
          }
        if (eiid <= m_num_ids)
          {
            const uint32_t girq
                = m_eiid_global_irq[eiid].load (ktl::memory_order_acquire);
            if (girq != IMSIC_GLOBAL_IRQ_UNBOUND)
              {
                irq_dispatch (girq);
              }
            else
              {
                irq_dispatch_hwirq (this, eiid);
              }
            continue;
          }
        irq_note_spurious (base_irq ());
      }
  }

  [[nodiscard]] lx::result<uint32_t>
  alloc_source_eiid (uint32_t global_irq, cpu_id_t target_cpu) noexcept
  {
    if (global_irq >= MAX_IRQS || target_cpu >= MAX_CPUS
        || !m_cpu_valid[target_cpu])
      {
        return lx::error (LX_ERR_INVALID_ARGS);
      }

    uint32_t eiid = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      if (!m_active.load (ktl::memory_order_relaxed))
        {
          return lx::error (LX_ERR_BAD_STATE);
        }
      for (uint32_t id = IMSIC_FIRST_DYNAMIC_EIID; id <= m_num_ids; ++id)
        {
          if (!m_eiid_used[id])
            {
              m_eiid_used[id] = true;
              m_eiid_target_cpu[id] = target_cpu;
              m_eiid_global_irq[id].store (global_irq,
                                           ktl::memory_order_release);
              eiid = id;
              break;
            }
        }
    }
    if (eiid == 0)
      {
        return lx::error (LX_ERR_NO_RESOURCES);
      }

    set_cpu_eie_bit (target_cpu, eiid, true);
    return lx::ok (eiid);
  }

  void
  free_source_eiid (uint32_t eiid) noexcept
  {
    if (eiid < IMSIC_FIRST_DYNAMIC_EIID || eiid > m_num_ids)
      {
        return;
      }

    cpu_id_t owner = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      if (!m_eiid_used[eiid])
        {
          return;
        }
      owner = m_eiid_target_cpu[eiid];
      m_eiid_global_irq[eiid].store (IMSIC_GLOBAL_IRQ_UNBOUND,
                                     ktl::memory_order_release);
      m_eiid_used[eiid] = false;
    }
    set_cpu_eie_bit (owner, eiid, false);
  }

  [[nodiscard]] lx::result<uint32_t>
  retarget_source_eiid (uint32_t eiid, cpu_id_t new_target_cpu) noexcept
  {
    if (eiid < IMSIC_FIRST_DYNAMIC_EIID || eiid > m_num_ids
        || new_target_cpu >= MAX_CPUS || !m_cpu_valid[new_target_cpu])
      {
        return lx::error (LX_ERR_INVALID_ARGS);
      }

    cpu_id_t old_cpu = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      if (!m_eiid_used[eiid])
        {
          return lx::error (LX_ERR_BAD_STATE);
        }
      old_cpu = m_eiid_target_cpu[eiid];
      m_eiid_target_cpu[eiid] = new_target_cpu;
    }

    if (old_cpu != new_target_cpu)
      {
        // Enable on new target BEFORE disabling on old target so no edge is
        // dropped during APLIC target[] reprogramming.
        set_cpu_eie_bit (new_target_cpu, eiid, true);
        if (old_cpu < MAX_CPUS)
          {
            set_cpu_eie_bit (old_cpu, eiid, false);
          }
      }
    return lx::ok (m_cpu_hart_index[new_target_cpu]);
  }

  [[nodiscard]] lx::result<uint32_t>
  cpu_hart_index (cpu_id_t cpu_id) const noexcept
  {
    if (cpu_id >= MAX_CPUS || !m_cpu_valid[cpu_id])
      {
        return lx::error (LX_ERR_INVALID_ARGS);
      }
    return lx::ok (m_cpu_hart_index[cpu_id]);
  }

  // ---- irq_controller overrides ----

  lx_status_t
  mask (uint32_t hwirq) noexcept override
  {
    if (hwirq < IMSIC_FIRST_DYNAMIC_EIID || hwirq > m_num_ids)
      {
        return LX_ERR_INVALID_ARGS;
      }
    cpu_id_t target = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      target = m_eiid_target_cpu[hwirq];
    }
    set_cpu_eie_bit (target, hwirq, false);
    return LX_OK;
  }

  lx_status_t
  unmask (uint32_t hwirq) noexcept override
  {
    if (hwirq < IMSIC_FIRST_DYNAMIC_EIID || hwirq > m_num_ids)
      {
        return LX_ERR_INVALID_ARGS;
      }
    cpu_id_t target = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      target = m_eiid_target_cpu[hwirq];
    }
    set_cpu_eie_bit (target, hwirq, true);
    return LX_OK;
  }

  void
  eoi (uint32_t) noexcept override
  {
    // Atomically cleared by `csrrw ..., stopei, zero` during claim.
  }

  lx_status_t
  disable_line (uint32_t hwirq) noexcept override
  {
    return mask (hwirq);
  }

  lx_status_t
  enable_line (uint32_t hwirq) noexcept override
  {
    return unmask (hwirq);
  }

  lx_status_t
  configure (uint32_t hwirq, irq_trigger_mode mode,
             irq_polarity polarity) noexcept override
  {
    if (hwirq < IMSIC_FIRST_DYNAMIC_EIID || hwirq > m_num_ids)
      {
        return LX_ERR_INVALID_ARGS;
      }
    // IMSIC MSIs are strictly edge-triggered message writes.
    if (mode != irq_trigger_mode::EDGE || polarity != irq_polarity::HIGH)
      {
        return LX_ERR_NOT_SUPPORTED;
      }
    return LX_OK;
  }

  lx_status_t
  set_affinity (uint32_t hwirq, const cpu_set &targets) noexcept override
  {
    if (hwirq < IMSIC_FIRST_DYNAMIC_EIID || hwirq > m_num_ids
        || targets.empty ())
      {
        return LX_ERR_INVALID_ARGS;
      }
    const auto first = targets.find_first ();
    if (!first || *first >= MAX_CPUS || !m_cpu_valid[*first])
      {
        return LX_ERR_INVALID_ARGS;
      }
    const auto res = retarget_source_eiid (hwirq, *first);
    return res.is_ok () ? LX_OK : res.error_value ();
  }

  void
  init_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    const cpu_id_t cid = cur_cpu ()->cpu_id;
    LX_ASSERT (cid < MAX_CPUS && m_cpu_valid[cid]);

    // Sync full local EIE bitmap (includes EIID 1 for IPI), open threshold,
    // and enable IMSIC delivery to SEIP.
    sync_local_eie_full (cid);
    imsic_csr_write (IMSIC_EITHRESHOLD, IMSIC_EITHRESHOLD_ALLOW_ALL);
    imsic_csr_write (IMSIC_EIDELIVERY, IMSIC_EIDELIVERY_ENABLED);
  }

  void
  shutdown_cpu () noexcept override
  {
    LX_ASSERT (arch_irqs_disabled ());
    imsic_csr_write (IMSIC_EIDELIVERY, IMSIC_EIDELIVERY_DISABLED);
  }

  lx_status_t
  suspend_cpu () noexcept override
  {
    shutdown_cpu ();
    return LX_OK;
  }

  lx_status_t
  resume_cpu () noexcept override
  {
    init_cpu ();
    return LX_OK;
  }

  [[nodiscard]] bool
  msi_is_supported () const noexcept override
  {
    return is_active ();
  }

  [[nodiscard]] lx::result<irq_msi_block>
  msi_alloc_block (uint32_t count, bool is_msix) noexcept override
  {
    if (count == 0 || count > 32 || (count & (count - 1u)) != 0)
      {
        return lx::error (LX_ERR_INVALID_ARGS);
      }

    constexpr cpu_id_t default_target_cpu = 0;
    if (!m_cpu_valid[default_target_cpu])
      {
        return lx::error (LX_ERR_BAD_STATE);
      }

    uint32_t base_eiid = 0;
    {
      irq_spin_lock_guard guard (&m_lock);
      if (!m_active.load (ktl::memory_order_relaxed))
        {
          return lx::error (LX_ERR_BAD_STATE);
        }
      // Align naturally to `count` so PCI MSI devices can OR low message bits.
      const uint32_t start = (count > IMSIC_FIRST_DYNAMIC_EIID)
                                 ? count
                                 : IMSIC_FIRST_DYNAMIC_EIID;
      for (uint32_t id = start; id + count - 1u <= m_num_ids; id += count)
        {
          bool all_free = true;
          for (uint32_t j = 0; j < count; ++j)
            {
              if (m_eiid_used[id + j])
                {
                  all_free = false;
                  break;
                }
            }
          if (all_free)
            {
              for (uint32_t j = 0; j < count; ++j)
                {
                  m_eiid_used[id + j] = true;
                  m_eiid_target_cpu[id + j] = default_target_cpu;
                  m_eiid_global_irq[id + j].store (base_irq () + id + j,
                                                   ktl::memory_order_release);
                }
              base_eiid = id;
              break;
            }
        }
    }

    if (base_eiid == 0)
      {
        return lx::error (LX_ERR_NO_RESOURCES);
      }

    irq_msi_block block{};
    block.target_addr = m_cpu_mmio_paddr[default_target_cpu];
    block.target_data = base_eiid;
    block.base_irq = base_irq () + base_eiid;
    block.num_irqs = count;
    block.is_msix = is_msix;
    block.allocated = true;
    return lx::ok (block);
  }

  void
  msi_free_block (irq_msi_block *block) noexcept override
  {
    if (block == nullptr || !block->allocated || block->num_irqs == 0)
      {
        return;
      }
    if (block->base_irq < base_irq ())
      {
        return;
      }
    const uint32_t base_eiid = block->base_irq - base_irq ();
    if (base_eiid < IMSIC_FIRST_DYNAMIC_EIID
        || base_eiid + block->num_irqs - 1u > m_num_ids)
      {
        return;
      }

    for (uint32_t j = 0; j < block->num_irqs; ++j)
      {
        free_source_eiid (base_eiid + j);
      }
    block->allocated = false;
  }

  lx_status_t
  msi_mask_unmask (const irq_msi_block *block, uint32_t msi_id,
                   bool do_mask) noexcept override
  {
    if (block == nullptr || !block->allocated || msi_id >= block->num_irqs)
      {
        return LX_ERR_INVALID_ARGS;
      }
    if (block->base_irq < base_irq ())
      {
        return LX_ERR_INVALID_ARGS;
      }
    const uint32_t eiid = (block->base_irq - base_irq ()) + msi_id;
    return do_mask ? mask (eiid) : unmask (eiid);
  }

private:
  void
  sync_local_eie_full (cpu_id_t cid) noexcept
  {
    (void)m_eie_dirty[cid].exchange (false, ktl::memory_order_acq_rel);
    for (uint32_t w = 0; w < m_num_words; ++w)
      {
        uint64_t val = m_desired_eie[cid][w].load (ktl::memory_order_acquire);
        if (w == 0)
          {
            val |= (uint64_t{ 1 } << AIA_IMSIC_IPI_EIID);
          }
        // RV64 AIA §3.7: only even EIE indirect indices (0xC0 + 2*w) exist.
        imsic_csr_write (IMSIC_EIE0 + (uint64_t{ 2 } * w), val);
      }
  }

  void
  sync_local_eie_if_dirty (cpu_id_t cid) noexcept
  {
    if (m_eie_dirty[cid].exchange (false, ktl::memory_order_acq_rel))
      {
        sync_local_eie_full (cid);
      }
  }

  void
  set_cpu_eie_bit (cpu_id_t target_cpu, uint32_t eiid, bool enable) noexcept
  {
    LX_DEBUG_ASSERT (target_cpu < MAX_CPUS);
    const uint32_t word = eiid / 64u;
    const uint64_t bit = uint64_t{ 1 } << (eiid % 64u);

    if (enable)
      {
        m_desired_eie[target_cpu][word].fetch_or (bit,
                                                  ktl::memory_order_acq_rel);
      }
    else
      {
        m_desired_eie[target_cpu][word].fetch_and (~bit,
                                                   ktl::memory_order_acq_rel);
      }

    m_eie_dirty[target_cpu].store (true, ktl::memory_order_release);

    // If modifying the local CPU, update hardware CSRs immediately; otherwise
    // wake the remote online hart with an IPI so it flushes its EIE CSRs.
    const arch_irq_state_t flags = arch_irq_save ();
    const cpu_id_t local_cid = cur_cpu ()->cpu_id;
    if (local_cid == target_cpu)
      {
        sync_local_eie_full (local_cid);
      }
    else if (m_cpu_valid[target_cpu] && cpu_by_id (target_cpu)->is_online ())
      {
        send_ipi_cpu (target_cpu);
      }
    arch_irq_restore (flags);
  }

  irq_spin_lock m_lock;
  ktl::atomic<bool> m_active{ false };
  uint32_t m_num_ids = 0;
  uint32_t m_num_words = 0;

  ktl::array<uint32_t, MAX_CPUS> m_cpu_hart_index{};
  ktl::array<uintptr_t, MAX_CPUS> m_cpu_mmio_vaddr{};
  ktl::array<uint64_t, MAX_CPUS> m_cpu_mmio_paddr{};
  ktl::array<bool, MAX_CPUS> m_cpu_valid{};

  ktl::array<bool, AIA_IMSIC_MAX_IDS + 1> m_eiid_used TA_GUARDED (m_lock){};
  ktl::array<cpu_id_t, AIA_IMSIC_MAX_IDS + 1>
      m_eiid_target_cpu TA_GUARDED (m_lock){};
  ktl::array<ktl::atomic<uint32_t>, AIA_IMSIC_MAX_IDS + 1> m_eiid_global_irq{};

  // Per-CPU desired EIE bitmasks synchronized onto local hart CSRs.
  ktl::array<ktl::array<ktl::atomic<uint64_t>, IMSIC_MAX_WORDS>, MAX_CPUS>
      m_desired_eie{};
  ktl::array<ktl::atomic<bool>, MAX_CPUS> m_eie_dirty{};
};

constinit imsic_controller g_imsic{};

} // namespace

void
imsic_register_cpu_file (cpu_id_t cpu_id, uint32_t hart_index,
                         uintptr_t mmio_vaddr, uint64_t mmio_paddr) noexcept
{
  g_imsic.register_cpu_file (cpu_id, hart_index, mmio_vaddr, mmio_paddr);
}

lx_status_t
imsic_init (uint32_t num_ids, uint32_t base_global_irq) noexcept
{
  const lx_status_t st = g_imsic.init (num_ids, base_global_irq);
  if (st != LX_OK)
    {
      return st;
    }
  riscv_register_external_irq_handler (&imsic_handle_irq);
  return LX_OK;
}

bool
imsic_is_active () noexcept
{
  return g_imsic.is_active ();
}

void
imsic_send_ipi_cpu (cpu_id_t target_cpu) noexcept
{
  g_imsic.send_ipi_cpu (target_cpu);
}

void
imsic_handle_irq () noexcept
{
  g_imsic.handle_irq ();
}

lx::result<uint32_t>
imsic_alloc_source_eiid (uint32_t global_irq, cpu_id_t target_cpu) noexcept
{
  return g_imsic.alloc_source_eiid (global_irq, target_cpu);
}

void
imsic_free_source_eiid (uint32_t eiid) noexcept
{
  g_imsic.free_source_eiid (eiid);
}

lx::result<uint32_t>
imsic_retarget_source_eiid (uint32_t eiid, cpu_id_t new_target_cpu) noexcept
{
  return g_imsic.retarget_source_eiid (eiid, new_target_cpu);
}

lx::result<uint32_t>
imsic_cpu_hart_index (cpu_id_t cpu_id) noexcept
{
  return g_imsic.cpu_hart_index (cpu_id);
}
