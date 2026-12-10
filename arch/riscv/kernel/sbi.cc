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
 * Adapted from Fuchsia Zircon's arch/riscv64/sbi.cc (MIT license).
 */
// RISC-V Supervisor Binary Interface (SBI) extension probing and wrappers.

#define KLOG_TAG "sbi: "
#define LOCAL_TRACE 0

#include <arch/sbi.h>

#include <inttypes.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/string_view.h>
#include <libc/stdio.h>
#include <libc/string-file.h>
#include <lume/klog.h>
#include <lume/trace.h>

namespace
{

uint32_t g_supported_extensions = 0;

template <typename Callable>
void
for_every_extension (Callable callable)
{
  callable (sbi_extension::BASE, "BASE", arch::riscv_sbi_eid::BASE);
  callable (sbi_extension::TIMER, "TIMER", arch::riscv_sbi_eid::TIMER);
  callable (sbi_extension::IPI, "IPI", arch::riscv_sbi_eid::IPI);
  callable (sbi_extension::RFENCE, "RFENCE", arch::riscv_sbi_eid::RFENCE);
  callable (sbi_extension::HART, "HSM", arch::riscv_sbi_eid::HART);
  callable (sbi_extension::SYSTEM_RESET, "SRST",
            arch::riscv_sbi_eid::SYSTEM_RESET);
  callable (sbi_extension::PMU, "PMU", arch::riscv_sbi_eid::PMU);
  callable (sbi_extension::DBCN, "DBCN", arch::riscv_sbi_eid::DBCN);
  callable (sbi_extension::SUSP, "SUSP", arch::riscv_sbi_eid::SUSP);
  callable (sbi_extension::CPPC, "CPPC", arch::riscv_sbi_eid::CPPC);
}

} // namespace

lx_status_t
riscv_sbi_status_to_lx_status (arch::riscv_sbi_error error) noexcept
{
  switch (error)
    {
    case arch::riscv_sbi_error::SUCCESS:
      return LX_OK;
    case arch::riscv_sbi_error::FAILED:
      return LX_ERR_INTERNAL;
    case arch::riscv_sbi_error::NOT_SUPPORTED:
      return LX_ERR_NOT_SUPPORTED;
    case arch::riscv_sbi_error::INVALID_PARAM:
    case arch::riscv_sbi_error::INVALID_ADDRESS:
      return LX_ERR_INVALID_ARGS;
    case arch::riscv_sbi_error::DENIED:
      return LX_ERR_ACCESS_DENIED;
    case arch::riscv_sbi_error::NO_SHMEM:
      return LX_ERR_NO_RESOURCES;
    case arch::riscv_sbi_error::ALREADY_AVAILABLE:
    case arch::riscv_sbi_error::ALREADY_STARTED:
    case arch::riscv_sbi_error::ALREADY_STOPPED:
    default:
      return LX_ERR_BAD_STATE;
    }
}

bool
riscv_sbi_has_extension (sbi_extension ext) noexcept
{
  return (g_supported_extensions & (1u << static_cast<uint8_t> (ext))) != 0;
}

void
riscv_sbi_early_init () noexcept
{
  g_supported_extensions = 0;

  for_every_extension (
      [] (sbi_extension ext, const char *, arch::riscv_sbi_eid eid) noexcept
        {
          if (ext == sbi_extension::BASE)
            {
              g_supported_extensions |= (1u << static_cast<uint8_t> (ext));
              return;
            }

          const arch::riscv_sbi_ret ret
              = arch::riscv_sbi::probe_extension (eid);
          if (ret.error == arch::riscv_sbi_error::SUCCESS && ret.value != 0)
            {
              g_supported_extensions |= (1u << static_cast<uint8_t> (ext));
            }
        });
}

void
riscv_sbi_init () noexcept
{
  const uint64_t mvendorid
      = static_cast<uint64_t> (arch::riscv_sbi::get_mvendorid ().value);
  const uint64_t marchid
      = static_cast<uint64_t> (arch::riscv_sbi::get_marchid ().value);
  const uint64_t mimpid
      = static_cast<uint64_t> (arch::riscv_sbi::get_mimpid ().value);

  KLOG_INFO ("mvendorid %#" PRIx64 " marchid %#" PRIx64 " mimpid %#" PRIx64
             "\n",
             mvendorid, marchid, mimpid);

  const uint64_t spec
      = static_cast<uint64_t> (arch::riscv_sbi::get_spec_version ().value);
  const uint64_t impl_id
      = static_cast<uint64_t> (arch::riscv_sbi::get_impl_id ().value);
  const uint64_t impl_ver
      = static_cast<uint64_t> (arch::riscv_sbi::get_impl_version ().value);

  KLOG_INFO ("spec %" PRIu64 ".%" PRIu64 " impl_id %#" PRIx64
             " impl_version %#" PRIx64 "\n",
             (spec >> 24) & 0x7fu, spec & ((uint64_t{ 1 } << 24) - 1u),
             impl_id, impl_ver);

  ktl::array<char, 128> ext_buf{};
  string_file sf ({ ext_buf.data (), ext_buf.size () });
  for_every_extension (
      [&sf] (sbi_extension ext, const char *name, arch::riscv_sbi_eid) noexcept
        {
          if (riscv_sbi_has_extension (ext))
            {
              fprintf (&sf, "%s ", name);
            }
        });
  const ktl::string_view exts = sf.as_string_view ();
  KLOG_INFO ("extensions: %.*s\n", static_cast<int> (exts.size ()),
             exts.data ());
}

lx_status_t
sbi_send_ipi (arch::hart_mask mask, arch::hart_mask_base mask_base) noexcept
{
  LTRACEF ("hart_mask %#" PRIxPTR ", mask_base %" PRIuPTR "\n", mask,
           mask_base);
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::send_ipi (mask, mask_base).error);
}

lx_status_t
sbi_hart_start (arch::hart_id hart_id, uintptr_t start_addr,
                uint64_t opaque) noexcept
{
  LTRACEF ("hart_id %" PRIu64 ", start_addr %#" PRIxPTR ", opaque %#" PRIx64
           "\n",
           hart_id, start_addr, opaque);
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::hart_start (hart_id, start_addr, opaque).error);
}

lx_status_t
sbi_hart_stop () noexcept
{
  LTRACEF ("stopping local hart\n");
  return riscv_sbi_status_to_lx_status (arch::riscv_sbi::hart_stop ().error);
}

lx::result<arch::riscv_sbi_hart_state>
sbi_hart_get_status (arch::hart_id hart_id) noexcept
{
  const arch::riscv_sbi_ret ret = arch::riscv_sbi::hart_get_status (hart_id);
  if (ret.error != arch::riscv_sbi_error::SUCCESS)
    {
      return lx::error (riscv_sbi_status_to_lx_status (ret.error));
    }

  const auto state = static_cast<arch::riscv_sbi_hart_state> (ret.value);
  switch (state)
    {
    case arch::riscv_sbi_hart_state::STARTED:
    case arch::riscv_sbi_hart_state::STOPPED:
    case arch::riscv_sbi_hart_state::START_PENDING:
    case arch::riscv_sbi_hart_state::STOP_PENDING:
    case arch::riscv_sbi_hart_state::SUSPENDED:
    case arch::riscv_sbi_hart_state::SUSPEND_PENDING:
    case arch::riscv_sbi_hart_state::RESUME_PENDING:
      return lx::ok (state);
    default:
      return lx::error (LX_ERR_INTERNAL);
    }
}

lx_status_t
sbi_remote_fence_i (arch::hart_mask mask,
                    arch::hart_mask_base mask_base) noexcept
{
  LTRACEF ("hart_mask %#" PRIxPTR ", mask_base %" PRIuPTR "\n", mask,
           mask_base);
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::remote_fence_i (mask, mask_base).error);
}

lx_status_t
sbi_remote_sfence_vma (arch::hart_mask mask, arch::hart_mask_base mask_base,
                       uintptr_t start, uintptr_t size) noexcept
{
  LTRACEF ("start %#" PRIxPTR ", size %#" PRIxPTR ", hart_mask %#" PRIxPTR
           ", mask_base %" PRIuPTR "\n",
           start, size, mask, mask_base);
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::remote_sfence_vma (mask, mask_base, start, size).error);
}

lx_status_t
sbi_remote_sfence_vma_asid (arch::hart_mask mask,
                            arch::hart_mask_base mask_base, uintptr_t start,
                            uintptr_t size, uint64_t asid) noexcept
{
  LTRACEF ("start %#" PRIxPTR ", size %#" PRIxPTR ", asid %" PRIu64
           ", hart_mask %#" PRIxPTR ", mask_base %" PRIuPTR "\n",
           start, size, asid, mask, mask_base);
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::remote_sfence_vma_asid (mask, mask_base, start, size,
                                               asid)
          .error);
}

lx_status_t
sbi_debug_console_write_byte (uint8_t byte) noexcept
{
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::debug_console_write_byte (byte).error);
}

lx_status_t
sbi_shutdown () noexcept
{
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::system_reset (arch::riscv_sbi_reset_type::SHUTDOWN,
                                     arch::riscv_sbi_reset_reason::NONE)
          .error);
}

lx_status_t
sbi_reset () noexcept
{
  return riscv_sbi_status_to_lx_status (
      arch::riscv_sbi::system_reset (arch::riscv_sbi_reset_type::WARM_REBOOT,
                                     arch::riscv_sbi_reset_reason::NONE)
          .error);
}
