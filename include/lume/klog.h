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
// Kernel ring-buffer logging interface (klog).

#ifndef LUME_KLOG_H
#define LUME_KLOG_H

#include <stddef.h>
#include <stdint.h>

#include <ktl/array.h>
#include <ktl/string_view.h>
#include <libc/stdarg.h>
#include <lume/compiler.h>
#include <lume/status.h>

// RFC 5424 / syslog severity encoding (0..7).
// All 8 levels have matching KLOG_* macros; subsystems typically prefer
// EMERG, ERR, WARN, INFO, and DEBUG for day-to-day logging.
enum class log_level : uint8_t
{
  EMERG = 0,
  ALERT = 1,
  CRIT = 2,
  ERR = 3,
  WARN = 4,
  NOTICE = 5,
  INFO = 6,
  DEBUG = 7,
};

#ifndef CONFIG_KLOG_BUF_SHIFT
#define CONFIG_KLOG_BUF_SHIFT 17
#endif

#ifndef CONFIG_KLOG_MAX_RECORD
#define CONFIG_KLOG_MAX_RECORD 512
#endif

#ifndef CONFIG_KLOG_DEFAULT_CONSOLE_LEVEL
#define CONFIG_KLOG_DEFAULT_CONSOLE_LEVEL 6
#endif

inline constexpr size_t KLOG_BUF_SHIFT = CONFIG_KLOG_BUF_SHIFT;
static_assert (KLOG_BUF_SHIFT >= 12 && KLOG_BUF_SHIFT <= 24);
inline constexpr size_t KLOG_BUF_SIZE = size_t{ 1 } << KLOG_BUF_SHIFT;
inline constexpr size_t KLOG_BUF_MASK = KLOG_BUF_SIZE - 1u;

inline constexpr size_t KLOG_RECORD_ALIGN = 4u;
inline constexpr size_t KLOG_MAX_RECORD = CONFIG_KLOG_MAX_RECORD;
static_assert (KLOG_MAX_RECORD >= 256u && KLOG_MAX_RECORD <= 1024u);
static_assert ((KLOG_MAX_RECORD % KLOG_RECORD_ALIGN) == 0u);

static_assert (CONFIG_KLOG_DEFAULT_CONSOLE_LEVEL >= 0
               && CONFIG_KLOG_DEFAULT_CONSOLE_LEVEL <= 7);
inline constexpr log_level KLOG_DEFAULT_CONSOLE_LEVEL
    = static_cast<log_level> (CONFIG_KLOG_DEFAULT_CONSOLE_LEVEL);

inline constexpr uint8_t KLOG_FLAG_TRUNCATED = 1u << 0;

// O(1) per-reader position in the klog ring buffer.
struct klog_cursor
{
  uint64_t seq = 0;
  uint64_t off = 0;
};

struct klog_record_hdr
{
  // First 4 bytes: always stored contiguously within a 4-byte aligned slot
  // and never split across the power-of-two ring wrap boundary.
  uint16_t fifo_len;
  uint16_t datalen;
  uint8_t level;
  uint8_t flags;
  uint16_t reserved;
  uint32_t cpu_id;
  uint32_t reserved2;
  uint64_t timestamp_ns;
  uint64_t tid;
  uint64_t seq;
};
static_assert (sizeof (klog_record_hdr) == 40u);

inline constexpr size_t KLOG_MAX_DATA
    = KLOG_MAX_RECORD - sizeof (klog_record_hdr);
static_assert (KLOG_MAX_DATA >= 200u);

struct klog_record
{
  klog_record_hdr hdr;
  ktl::array<char, KLOG_MAX_DATA> data;
};
static_assert (sizeof (klog_record) == KLOG_MAX_RECORD);

// Early single-CPU initialization before global threads or allocators exist.
void klog_init_early () noexcept;

// Drain pending early logs, switch from EARLY_SYNC to ASYNC_DUMPER mode, and
// start the background console dumper thread once the scheduler is online.
void klog_start_dumper () noexcept;

// Enter panic bypass mode owned by `panic_cpu`.  Non-owning CPUs observing
// panic mode silently drop writes instead of racing on console_write_panic ().
void klog_panic_enter (uint32_t panic_cpu) noexcept;

// Best-effort drain of unflushed ring-buffer tail records to
// console_write_panic (), called by the owning panic CPU after stopping other
// CPUs and before printing the panic banner.
void klog_panic_flush () noexcept;

// Returns true once klog_panic_enter () has been called.
[[nodiscard]] bool klog_in_panic () noexcept;

// Returns true if in panic mode and `cpu_id` is the owning panic CPU.
[[nodiscard]] bool klog_is_panic_cpu (uint32_t cpu_id) noexcept;

// Core logging entry points (callable from any execution context).
void klog_printf (log_level level, const char *fmt, ...)
    LX_PRINTF_FORMAT (2, 3);
void klog_vprintf (log_level level, const char *fmt, va_list ap);
lx_status_t klog_write (log_level level, ktl::string_view msg,
                        uint8_t flags = 0) noexcept;

// Reads the next record at `cursor` in O(1) time into `out` and advances
// `cursor`.  If the reader was lapped, snaps `cursor` to the oldest available
// record and stores the skipped count in `*dropped_out` (if non-null).
// Returns LX_OK on success or LX_ERR_SHOULD_WAIT when caught up.
[[nodiscard]] lx_status_t klog_read_next (klog_cursor &cursor,
                                          klog_record *out,
                                          uint64_t *dropped_out) noexcept;

// Returns the current write frontier { next_seq, head_off }.
[[nodiscard]] klog_cursor klog_head_cursor () noexcept;

// Runtime console verbosity threshold (records are still retained in the ring).
void klog_set_console_level (log_level max_level) noexcept;
[[nodiscard]] log_level klog_get_console_level () noexcept;

// Optional per-file subsystem prefix, e.g. `#define KLOG_TAG "pmm: "`.
#ifndef KLOG_TAG
#define KLOG_TAG ""
#endif

#define KLOG_EMERG(fmt, ...)                                                  \
  klog_printf (log_level::EMERG, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_ALERT(fmt, ...)                                                  \
  klog_printf (log_level::ALERT, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_CRIT(fmt, ...)                                                   \
  klog_printf (log_level::CRIT, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_ERR(fmt, ...)                                                    \
  klog_printf (log_level::ERR, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_WARN(fmt, ...)                                                   \
  klog_printf (log_level::WARN, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_NOTICE(fmt, ...)                                                 \
  klog_printf (log_level::NOTICE, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_INFO(fmt, ...)                                                   \
  klog_printf (log_level::INFO, KLOG_TAG fmt, ##__VA_ARGS__)

#ifdef CONFIG_DEBUG_KERNEL
#define KLOG_DEBUG(fmt, ...)                                                  \
  klog_printf (log_level::DEBUG, KLOG_TAG fmt, ##__VA_ARGS__)
#else
#define KLOG_DEBUG(fmt, ...)                                                  \
  do                                                                          \
    {                                                                         \
      if constexpr (false)                                                    \
        {                                                                     \
          klog_printf (log_level::DEBUG, KLOG_TAG fmt, ##__VA_ARGS__);        \
        }                                                                     \
    }                                                                         \
  while (0)
#endif

#endif // LUME_KLOG_H
