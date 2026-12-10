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
// RISC-V64 cross-CPU IPI delivery: direct AIA IMSIC MMIO fast path when
// active, falling back to SBI v0.2 sbi_send_ipi (supporting hart_id >= 64).

#include <arch/aia.h>
#include <arch/sbi.h>
#include <arch/trap.h>
#include <ktl/array.h>
#include <lume/arch_cpu.h>
#include <lume/assert.h>
#include <lume/cpu_local.h>

namespace
{

constexpr uint64_t HART_ID_INVALID = UINT64_MAX;

// Separate read-only mapping so cross-CPU IPI delivery never touches remote
// cpu_local Zone 2 cache lines (per percpu_infrastructure.md §3.3).
constinit ktl::array<uint64_t, MAX_CPUS> g_cpu_hart_ids{};

} // namespace

void
riscv_register_hart_id (cpu_id_t cpu_id, uint64_t hart_id) noexcept
{
  LX_ASSERT (cpu_id < MAX_CPUS);
  LX_ASSERT (hart_id != HART_ID_INVALID);
  g_cpu_hart_ids[cpu_id] = hart_id;
}

uint64_t
riscv_cpu_to_hart_id (cpu_id_t cpu_id) noexcept
{
  LX_DEBUG_ASSERT (cpu_id < MAX_CPUS);
  return g_cpu_hart_ids[cpu_id];
}

void
arch_send_ipi (const cpu_set &targets, ipi_reason reason) noexcept
{
  if (targets.empty ())
    {
      return;
    }

  const uint32_t bit = uint32_t{ 1 } << static_cast<uint32_t> (reason);

  // Publish pending software IPI bits on all target CPUs before signaling SBI.
  targets.for_each (
      [bit] (cpu_id_t cid) noexcept
        {
          cpu_by_id (cid)->ipi_pending.fetch_or (bit,
                                                 ktl::memory_order_release);
        });

  // Full barrier guarantees ipi_pending stores are visible before signaling.
  ktl::atomic_thread_fence (ktl::memory_order_seq_cst);

  // Fast path: direct AIA IMSIC MMIO write (avoids M-mode SBI ecall).
  if (imsic_is_active ())
    {
      targets.for_each ([] (cpu_id_t cid) noexcept
                          { imsic_send_ipi_cpu (cid); });
      return;
    }

  // Fallback: batch target harts into sliding 64-bit SBI hart_mask_base windows.
  cpu_set remaining = targets;
  while (!remaining.empty ())
    {
      uint64_t min_hart = HART_ID_INVALID;
      remaining.for_each (
          [&min_hart] (cpu_id_t cid) noexcept
            {
              const uint64_t hid = g_cpu_hart_ids[cid];
              if (hid < min_hart)
                {
                  min_hart = hid;
                }
            });

      const uint64_t base = min_hart;
      uint64_t mask = 0;
      remaining.for_each (
          [base, &mask, &remaining] (cpu_id_t cid) noexcept
            {
              const uint64_t hid = g_cpu_hart_ids[cid];
              if (hid >= base && (hid - base) < 64)
                {
                  mask |= (uint64_t{ 1 } << (hid - base));
                  remaining.clear (cid);
                }
            });

      const lx_status_t st = sbi_send_ipi (mask, base);
      LX_ASSERT_MSG (st == LX_OK, "sbi_send_ipi failed");
    }
}

[[noreturn]] void
arch_cpu_halt_offline () noexcept
{
  (void)arch_irq_save ();
  while (true)
    {
      __asm__ __volatile__ ("wfi" ::: "memory");
    }
}
