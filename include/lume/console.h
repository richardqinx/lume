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
// Kernel console backend registry and synchronous panic output interface.

#ifndef LUME_CONSOLE_H
#define LUME_CONSOLE_H

#include <stddef.h>
#include <stdint.h>

#include <kbl/enum_bits.h>
#include <ktl/string_view.h>
#include <lume/compiler.h>
#include <lume/klog.h>
#include <lume/status.h>

#ifndef CONFIG_CONSOLE_MAX_BACKENDS
#define CONFIG_CONSOLE_MAX_BACKENDS 8
#endif

inline constexpr size_t CONSOLE_MAX_BACKENDS = CONFIG_CONSOLE_MAX_BACKENDS;
static_assert (CONSOLE_MAX_BACKENDS >= 1 && CONSOLE_MAX_BACKENDS <= 32);

enum class LX_FLAG_ENUM console_flags : uint32_t
{
  NONE = 0,
  PRIMARY = 1u << 0,
  EARLY = 1u << 1,
  REPLAY_BOOT = 1u << 2,
  ENABLED = 1u << 3,
};
KBL_ENABLE_ENUM_BITS (console_flags)

// Polymorphic output-only kernel console backend (e.g. OpenSBI early console,
// lib/uart driver, framebuffer, or debugcon).  Registered into a fixed atomic
// slot table so panic output can traverse active backends lock-free.
//
// `name ()`, `flags ()`, and `min_level ()` are immutable while the backend is
// registered so lock-free panic traversal has no data races.
class console_backend
{
public:
  constexpr console_backend () noexcept = default;
  constexpr console_backend (ktl::string_view name,
                             console_flags flags = console_flags::NONE,
                             log_level min_level = log_level::DEBUG) noexcept
      : m_name (name), m_flags (flags), m_min_level (min_level)
  {
  }

  console_backend (const console_backend &) = delete;
  console_backend &operator= (const console_backend &) = delete;
  console_backend (console_backend &&) = delete;
  console_backend &operator= (console_backend &&) = delete;

  // Normal-mode output called by klog-dumper or early sync flush (NEVER called
  // while holding klog_lock).
  virtual void write (ktl::string_view text) noexcept = 0;

  // Panic-mode output called by the owning panic CPU with local IRQs disabled
  // after stop-other-CPUs.  Must not sleep or block on locks (e.g. lib/uart
  // write<null_lock_policy> with blocking::NO).
  virtual void write_panic (ktl::string_view text) noexcept = 0;

  [[nodiscard]] ktl::string_view
  name () const noexcept
  {
    return m_name;
  }

  [[nodiscard]] console_flags
  flags () const noexcept
  {
    return m_flags;
  }

  [[nodiscard]] log_level
  min_level () const noexcept
  {
    return m_min_level;
  }

  // Per-backend O(1) klog read cursor and lap-drop counter (owned by
  // early_console_lock in EARLY_SYNC mode, or console_io_mutex in
  // ASYNC_DUMPER mode).
  klog_cursor cursor{};
  uint64_t dropped_count = 0;

protected:
  ~console_backend () = default;

  void
  configure (ktl::string_view name, console_flags flags,
             log_level min_level) noexcept
  {
    m_name = name;
    m_flags = flags;
    m_min_level = min_level;
  }

private:
  ktl::string_view m_name{};
  console_flags m_flags = console_flags::NONE;
  log_level m_min_level = log_level::DEBUG;
};

// Registers a console backend.  If REPLAY_BOOT is set, starts cursor at {0, 0}
// to replay buffered boot logs; otherwise starts at klog_head_cursor ().
// Returns LX_ERR_INVALID_ARGS, LX_ERR_ALREADY_EXISTS, or LX_ERR_NO_RESOURCES
// on error.
[[nodiscard]] lx_status_t console_register (console_backend *be) noexcept;

// Replaces an EARLY backend with a real driver sharing the same physical line,
// inheriting `old_early->cursor` and `dropped_count` so boot logs are neither
// lost nor duplicated.  Valid in both EARLY_SYNC and ASYNC_DUMPER modes.
// Returns LX_ERR_INVALID_ARGS, LX_ERR_NOT_FOUND, or LX_ERR_ALREADY_EXISTS on
// error.
[[nodiscard]] lx_status_t
console_replace_early (console_backend *old_early,
                       console_backend *new_be) noexcept;

// Removes a console backend.  Returns only after any in-flight normal write ()
// on `be` has completed.
void console_unregister (console_backend *be) noexcept;

// Synchronously drains klog to all registered backends in EARLY_SYNC mode
// (used before klog_start_dumper () switches to asynchronous dumping).
void console_flush_early () noexcept;

// Writes directly to all registered backends via write_panic () on the owning
// panic CPU.  No-op if no backends are registered.
void console_write_panic (ktl::string_view text) noexcept;

// Returns true iff at least one console backend is currently registered.
[[nodiscard]] bool console_has_backends () noexcept;

#endif // LUME_CONSOLE_H
