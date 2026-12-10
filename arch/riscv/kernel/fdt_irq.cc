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
// RISC-V64 FDT interrupt controller discovery driver (AIA IMSIC/APLIC & PLIC)
// built on lib/devicetree.

#include <arch/fdt_irq.h>

#include <arch/aia.h>
#include <arch/plic.h>
#include <arch/trap.h>
#include <ktl/optional.h>
#include <ktl/string_view.h>
#include <lume/irq_controller.h>
#include <lume/klog.h>

namespace
{

constexpr uint32_t RISCV_IRQ_SEXT = 9;
constexpr uint64_t IMSIC_PAGE_SIZE = 0x1000;

[[nodiscard]] constexpr uint32_t
read_be32 (devicetree::byte_view bytes, size_t offset) noexcept
{
  return (static_cast<uint32_t> (bytes[offset]) << 24)
         | (static_cast<uint32_t> (bytes[offset + 1]) << 16)
         | (static_cast<uint32_t> (bytes[offset + 2]) << 8)
         | static_cast<uint32_t> (bytes[offset + 3]);
}

[[nodiscard]] bool
has_compatible (const devicetree::property_decoder &decoder,
                ktl::string_view target) noexcept
{
  const auto prop = decoder.find_property ("compatible");
  if (!prop.has_value ())
    {
      return false;
    }
  const auto list = prop->as_string_list ();
  if (!list.has_value ())
    {
      return false;
    }
  for (const auto item : *list)
    {
      if (item == target)
        {
          return true;
        }
    }
  return false;
}

[[nodiscard]] bool
is_plic_node (const devicetree::property_decoder &decoder) noexcept
{
  return has_compatible (decoder, "riscv,plic0")
         || has_compatible (decoder, "sifive,plic-1.0.0")
         || has_compatible (decoder, "thead,c900-plic");
}

[[nodiscard]] ktl::optional<cpu_id_t>
find_cpu_by_intc_phandle (const riscv_fdt_irq_info &info,
                          uint32_t phandle) noexcept
{
  if (phandle == 0)
    {
      return ktl::nullopt;
    }
  for (uint32_t i = 0; i < info.cpu_count; ++i)
    {
      if (info.cpus[i].valid && info.cpus[i].intc_phandle == phandle)
        {
          return i;
        }
    }
  return ktl::nullopt;
}

[[nodiscard]] ktl::optional<uint64_t>
decode_cpu_reg (const devicetree::property_value &prop) noexcept
{
  const auto bytes = prop.as_bytes ();
  if (bytes.size () == sizeof (uint32_t))
    {
      return prop.as_u32 ();
    }
  if (bytes.size () == sizeof (uint64_t))
    {
      return prop.as_u64 ();
    }
  return ktl::nullopt;
}

void
parse_plic_node (const devicetree::property_decoder &decoder,
                 riscv_fdt_irq_info &info) noexcept
{
  const auto [reg_prop, ndev_prop, irqs_ext_prop]
      = decoder.find_properties ("reg", "riscv,ndev", "interrupts-extended");
  if (!reg_prop.has_value () || !ndev_prop.has_value ()
      || !irqs_ext_prop.has_value ())
    {
      return;
    }

  const auto reg = reg_prop->as_reg (decoder);
  const auto ndev = ndev_prop->as_u32 ();
  if (!reg.has_value () || reg->size () == 0 || !ndev.has_value ())
    {
      return;
    }
  const auto raw_addr = (*reg)[0].address ();
  const auto raw_size = (*reg)[0].size ();
  if (!raw_addr.has_value () || !raw_size.has_value ())
    {
      return;
    }
  const auto phys_addr = decoder.translate_address (*raw_addr);
  if (!phys_addr.has_value ())
    {
      return;
    }

  const auto bytes = irqs_ext_prop->as_bytes ();
  if ((bytes.size () % (2u * sizeof (uint32_t))) != 0)
    {
      return;
    }

  riscv_fdt_plic_info plic{};
  plic.mmio_paddr = *phys_addr;
  plic.mmio_size = *raw_size;
  plic.num_sources = *ndev;

  const size_t num_pairs = bytes.size () / (2u * sizeof (uint32_t));
  bool found_any_sext = false;
  for (size_t idx = 0; idx < num_pairs; ++idx)
    {
      const uint32_t phandle = read_be32 (bytes, idx * 8u);
      const uint32_t irq_code = read_be32 (bytes, idx * 8u + 4u);
      if (irq_code != RISCV_IRQ_SEXT)
        {
          continue;
        }
      const auto cid = find_cpu_by_intc_phandle (info, phandle);
      if (cid.has_value ())
        {
          plic.cpu_s_contexts[*cid] = static_cast<uint32_t> (idx);
          plic.cpu_s_context_valid[*cid] = true;
          found_any_sext = true;
        }
    }

  if (found_any_sext)
    {
      plic.present = true;
      info.plic = plic;
    }
}

void
parse_imsic_node (const devicetree::property_decoder &decoder,
                  riscv_fdt_irq_info &info) noexcept
{
  const auto [reg_prop, num_ids_prop, irqs_ext_prop, phandle_prop,
              guest_bits_prop]
      = decoder.find_properties ("reg", "riscv,num-ids", "interrupts-extended",
                                 "phandle", "riscv,guest-index-bits");
  if (!reg_prop.has_value () || !num_ids_prop.has_value ()
      || !irqs_ext_prop.has_value ())
    {
      return;
    }

  const auto reg = reg_prop->as_reg (decoder);
  const auto num_ids = num_ids_prop->as_u32 ();
  if (!reg.has_value () || reg->size () == 0 || !num_ids.has_value ())
    {
      return;
    }

  const auto bytes = irqs_ext_prop->as_bytes ();
  if (bytes.empty () || (bytes.size () % (2u * sizeof (uint32_t))) != 0)
    {
      return;
    }

  // Distinguish S-mode IMSIC from M-mode IMSIC: S-mode IMSIC routes to SEXT
  // (irq_code == 9), whereas M-mode IMSIC routes to MEXT (irq_code == 11).
  const size_t num_pairs = bytes.size () / (2u * sizeof (uint32_t));
  bool is_smode = false;
  for (size_t idx = 0; idx < num_pairs; ++idx)
    {
      const uint32_t irq_code = read_be32 (bytes, idx * 8u + 4u);
      if (irq_code == RISCV_IRQ_SEXT)
        {
          is_smode = true;
          break;
        }
    }
  if (!is_smode)
    {
      return;
    }

  const uint32_t guest_bits = guest_bits_prop.has_value ()
                                  ? guest_bits_prop->as_u32 ().value_or (0)
                                  : 0;
  if (guest_bits >= 20)
    {
      return;
    }
  const uint64_t hart_stride = IMSIC_PAGE_SIZE << guest_bits;

  riscv_fdt_imsic_info imsic{};
  imsic.phandle
      = phandle_prop.has_value () ? phandle_prop->as_u32 ().value_or (0) : 0;
  imsic.num_ids = *num_ids;
  imsic.guest_index_bits = guest_bits;

  const auto base0_raw = (*reg)[0].address ();
  if (!base0_raw.has_value ())
    {
      return;
    }
  const auto base0_phys = decoder.translate_address (*base0_raw);
  if (!base0_phys.has_value ())
    {
      return;
    }

  bool mapped_any = false;
  for (size_t idx = 0; idx < num_pairs; ++idx)
    {
      const uint32_t phandle = read_be32 (bytes, idx * 8u);
      const uint32_t irq_code = read_be32 (bytes, idx * 8u + 4u);
      if (irq_code != RISCV_IRQ_SEXT)
        {
          continue;
        }
      const auto cid = find_cpu_by_intc_phandle (info, phandle);
      if (!cid.has_value ())
        {
          continue;
        }

      uint64_t file_paddr
          = *base0_phys + (static_cast<uint64_t> (idx) * hart_stride);
      if (reg->size () > idx)
        {
          const auto entry_raw = (*reg)[idx].address ();
          if (entry_raw.has_value ())
            {
              const auto entry_phys = decoder.translate_address (*entry_raw);
              if (entry_phys.has_value ())
                {
                  file_paddr = *entry_phys;
                }
            }
        }

      imsic.cpu_file_paddr[*cid] = file_paddr;
      imsic.cpu_hart_index[*cid] = static_cast<uint32_t> (idx);
      imsic.cpu_file_valid[*cid] = true;
      mapped_any = true;
    }

  if (mapped_any)
    {
      imsic.present = true;
      info.imsic = imsic;
    }
}

struct aplic_candidates
{
  ktl::array<riscv_fdt_aplic_info, 4> msi{};
  uint32_t msi_count = 0;
  riscv_fdt_aplic_info direct{};
};

void
parse_aplic_node (const devicetree::property_decoder &decoder,
                  const riscv_fdt_irq_info &info,
                  aplic_candidates &cands) noexcept
{
  // Skip parent M-mode APLIC domains that delegate to child S-mode APLICs.
  if (decoder.find_property ("riscv,children").has_value ())
    {
      return;
    }

  const auto [reg_prop, num_src_prop, msi_parent_prop, irqs_ext_prop]
      = decoder.find_properties ("reg", "riscv,num-sources", "msi-parent",
                                 "interrupts-extended");
  if (!reg_prop.has_value () || !num_src_prop.has_value ())
    {
      return;
    }

  const auto reg = reg_prop->as_reg (decoder);
  const auto num_src = num_src_prop->as_u32 ();
  if (!reg.has_value () || reg->size () == 0 || !num_src.has_value ())
    {
      return;
    }
  const auto raw_addr = (*reg)[0].address ();
  const auto raw_size = (*reg)[0].size ();
  if (!raw_addr.has_value () || !raw_size.has_value ())
    {
      return;
    }
  const auto phys_addr = decoder.translate_address (*raw_addr);
  if (!phys_addr.has_value ())
    {
      return;
    }

  riscv_fdt_aplic_info aplic{};
  aplic.mmio_paddr = *phys_addr;
  aplic.mmio_size = *raw_size;
  aplic.num_sources = *num_src;

  if (msi_parent_prop.has_value ())
    {
      const auto parent_phandle = msi_parent_prop->as_u32 ();
      if (!parent_phandle.has_value ())
        {
          return;
        }
      aplic.mode = aplic_delivery_mode::MSI;
      aplic.msi_parent_phandle = *parent_phandle;
      aplic.present = true;
      if (cands.msi_count < cands.msi.size ())
        {
          cands.msi[cands.msi_count++] = aplic;
        }
      return;
    }

  if (!irqs_ext_prop.has_value ())
    {
      return;
    }

  const auto bytes = irqs_ext_prop->as_bytes ();
  if (bytes.empty () || (bytes.size () % (2u * sizeof (uint32_t))) != 0)
    {
      return;
    }

  const size_t num_pairs = bytes.size () / (2u * sizeof (uint32_t));
  bool found_sext = false;
  for (size_t idx = 0; idx < num_pairs; ++idx)
    {
      const uint32_t phandle = read_be32 (bytes, idx * 8u);
      const uint32_t irq_code = read_be32 (bytes, idx * 8u + 4u);
      if (irq_code != RISCV_IRQ_SEXT)
        {
          continue;
        }
      const auto cid = find_cpu_by_intc_phandle (info, phandle);
      if (cid.has_value ())
        {
          aplic.cpu_idc[*cid] = static_cast<uint32_t> (idx);
          aplic.cpu_idc_valid[*cid] = true;
          found_sext = true;
        }
    }

  if (found_sext)
    {
      aplic.mode = aplic_delivery_mode::DIRECT;
      aplic.present = true;
      cands.direct = aplic;
    }
}

} // namespace

lx::result<riscv_fdt_irq_info>
riscv_fdt_parse_irqs (const devicetree::devicetree &dt) noexcept
{
  if (dt.size_bytes () == 0)
    {
      return lx::error (LX_ERR_INVALID_ARGS);
    }

  riscv_fdt_irq_info info{};
  uint32_t current_cpu = MAX_CPUS;

  // Pass 1: enumerate /cpus/cpu@* hart IDs and child interrupt-controller
  // phandles so Pass 2 can resolve interrupts-extended regardless of node order.
  dt.walk (
      [&info,
       &current_cpu] (const devicetree::node_path &path,
                      const devicetree::property_decoder &decoder) -> bool
        {
          if (path.is_child_of ("/cpus"))
            {
              current_cpu = MAX_CPUS;
              if (!decoder.is_status_ok ())
                {
                  return false;
                }
              const auto [dev_type, reg_prop]
                  = decoder.find_properties ("device_type", "reg");
              const bool is_cpu
                  = (dev_type.has_value ()
                     && dev_type->as_string ().value_or ("") == "cpu")
                    || path.back ().name () == "cpu";
              if (!is_cpu || !reg_prop.has_value ())
                {
                  return false;
                }
              const auto hart = decode_cpu_reg (*reg_prop);
              if (!hart.has_value () || info.cpu_count >= MAX_CPUS)
                {
                  return false;
                }
              current_cpu = info.cpu_count++;
              info.cpus[current_cpu].hart_id = *hart;
              info.cpus[current_cpu].valid = true;
              return true;
            }

          if (path.is_descendent_of ("/cpus") && current_cpu < MAX_CPUS
              && path.back ().name () == "interrupt-controller")
            {
              const auto phandle = decoder.find_property ("phandle");
              if (phandle.has_value ())
                {
                  info.cpus[current_cpu].intc_phandle
                      = phandle->as_u32 ().value_or (0);
                }
              return false;
            }

          return true;
        });

  if (info.cpu_count == 0)
    {
      return lx::error (LX_ERR_NOT_FOUND);
    }

  // Pass 2: discover S-mode IMSIC, APLIC, and PLIC nodes.
  aplic_candidates aplic_cands{};
  dt.walk (
      [&info,
       &aplic_cands] (const devicetree::node_path &,
                      const devicetree::property_decoder &decoder) -> bool
        {
          if (!decoder.is_status_ok ())
            {
              return false;
            }
          if (has_compatible (decoder, "riscv,imsics"))
            {
              parse_imsic_node (decoder, info);
            }
          else if (has_compatible (decoder, "riscv,aplic"))
            {
              parse_aplic_node (decoder, info, aplic_cands);
            }
          else if (is_plic_node (decoder))
            {
              parse_plic_node (decoder, info);
            }
          return true;
        });

  // Match an MSI-mode APLIC whose msi-parent points to our S-mode IMSIC;
  // otherwise select a Direct-mode S-mode APLIC if discovered.
  if (info.imsic.present)
    {
      for (uint32_t i = 0; i < aplic_cands.msi_count; ++i)
        {
          const auto &cand = aplic_cands.msi[i];
          if (info.imsic.phandle == 0
              || cand.msi_parent_phandle == info.imsic.phandle)
            {
              info.aplic = cand;
              break;
            }
        }
    }
  if (!info.aplic.present && aplic_cands.direct.present)
    {
      info.aplic = aplic_cands.direct;
    }

  if (!info.imsic.present && !info.aplic.present && !info.plic.present)
    {
      return lx::error (LX_ERR_NOT_FOUND);
    }

  return lx::ok (info);
}

lx_status_t
riscv_fdt_init_irqs (const devicetree::devicetree &dt,
                     kbl::inline_function<uintptr_t (uint64_t)> phys_to_virt,
                     uint32_t base_global_irq) noexcept
{
  if (!phys_to_virt || base_global_irq >= MAX_IRQS)
    {
      return LX_ERR_INVALID_ARGS;
    }

  const auto parsed = riscv_fdt_parse_irqs (dt);
  if (parsed.is_error ())
    {
      return parsed.error_value ();
    }
  const riscv_fdt_irq_info &info = parsed.value ();

  for (uint32_t cid = 0; cid < info.cpu_count; ++cid)
    {
      if (info.cpus[cid].valid)
        {
          riscv_register_hart_id (cid, info.cpus[cid].hart_id);
        }
    }

  // Preference 1: AIA IMSIC (optionally paired with MSI-mode APLIC).
  if (info.imsic.present)
    {
      for (uint32_t cid = 0; cid < info.cpu_count; ++cid)
        {
          if (!info.imsic.cpu_file_valid[cid])
            {
              continue;
            }
          const uintptr_t vaddr
              = phys_to_virt (info.imsic.cpu_file_paddr[cid]);
          if (vaddr == 0)
            {
              return LX_ERR_INVALID_ARGS;
            }
          imsic_register_cpu_file (cid, info.imsic.cpu_hart_index[cid], vaddr,
                                   info.imsic.cpu_file_paddr[cid]);
        }

      const bool pair_aplic
          = info.aplic.present && info.aplic.mode == aplic_delivery_mode::MSI;
      const uint32_t aplic_span
          = pair_aplic ? (info.aplic.num_sources + 1u) : 0;
      if (base_global_irq + aplic_span >= MAX_IRQS)
        {
          return LX_ERR_NO_RESOURCES;
        }

      const uint32_t imsic_base = base_global_irq + aplic_span;
      const uint32_t avail_slots = MAX_IRQS - imsic_base;
      uint32_t effective_ids = info.imsic.num_ids;
      if (effective_ids + 1u > avail_slots)
        {
          const uint32_t clamped_chunks = avail_slots / 64u;
          if (clamped_chunks == 0)
            {
              return LX_ERR_NO_RESOURCES;
            }
          effective_ids = (clamped_chunks * 64u) - 1u;
        }

      lx_status_t st = imsic_init (effective_ids, imsic_base);
      if (st != LX_OK)
        {
          KLOG_ERR ("riscv_fdt: imsic_init failed: %d", st);
          return st;
        }

      if (pair_aplic)
        {
          const uintptr_t aplic_vaddr = phys_to_virt (info.aplic.mmio_paddr);
          if (aplic_vaddr == 0)
            {
              return LX_ERR_INVALID_ARGS;
            }
          st = aplic_init (aplic_vaddr, info.aplic.num_sources,
                           base_global_irq, aplic_delivery_mode::MSI);
          if (st != LX_OK)
            {
              KLOG_ERR ("riscv_fdt: aplic_init (MSI) failed: %d", st);
              return st;
            }
        }
      return LX_OK;
    }

  // Preference 2: AIA APLIC in Direct mode (DM=0).
  if (info.aplic.present && info.aplic.mode == aplic_delivery_mode::DIRECT)
    {
      for (uint32_t cid = 0; cid < info.cpu_count; ++cid)
        {
          if (info.aplic.cpu_idc_valid[cid])
            {
              aplic_register_cpu_idc (cid, info.aplic.cpu_idc[cid]);
            }
        }
      const uintptr_t aplic_vaddr = phys_to_virt (info.aplic.mmio_paddr);
      if (aplic_vaddr == 0)
        {
          return LX_ERR_INVALID_ARGS;
        }
      return aplic_init (aplic_vaddr, info.aplic.num_sources, base_global_irq,
                         aplic_delivery_mode::DIRECT);
    }

  // Preference 3: Legacy RISC-V PLIC.
  if (info.plic.present)
    {
      for (uint32_t cid = 0; cid < info.cpu_count; ++cid)
        {
          if (info.plic.cpu_s_context_valid[cid])
            {
              plic_register_cpu_context (cid, info.plic.cpu_s_contexts[cid]);
            }
        }
      const uintptr_t plic_vaddr = phys_to_virt (info.plic.mmio_paddr);
      if (plic_vaddr == 0)
        {
          return LX_ERR_INVALID_ARGS;
        }
      return plic_init (plic_vaddr, info.plic.num_sources + 1u,
                        base_global_irq);
    }

  return LX_ERR_NOT_FOUND;
}
