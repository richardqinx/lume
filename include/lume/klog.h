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

#include <ktl/string_view.h>
#include <libc/stdarg.h>
#include <lume/status.h>

// RFC 5424 / syslog severity encoding (0..7).
// Kernel subsystems normally use the 5 active levels: EMERG, ERR, WARN, INFO,
// and DEBUG.  ALERT, CRIT, and NOTICE preserve standard numeric encoding.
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

inline constexpr size_t KLOG_BUF_SIZE = 128u * 1024u;
inline constexpr size_t KLOG_BUF_MASK = KLOG_BUF_SIZE - 1u;
inline constexpr size_t KLOG_MAX_RECORD = 256u;
inline constexpr size_t KLOG_RECORD_ALIGN = 4u;

inline constexpr uint8_t KLOG_FLAG_TRUNCATED = 1u << 0;

struct klog_record_hdr
{
  // Low 12 bits: padded FIFO byte length; bits 12..23: unpadded read length.
  uint32_t preamble;
  uint16_t datalen;
  uint8_t level;
  uint8_t flags;
  uint32_t cpu_id;
  uint32_t reserved;
  uint64_t timestamp_ns;
  uint64_t tid;
  uint64_t seq;
};

inline constexpr size_t KLOG_MAX_DATA
    = KLOG_MAX_RECORD - sizeof (klog_record_hdr);

struct klog_record
{
  klog_record_hdr hdr;
  char data[KLOG_MAX_DATA];
};
static_assert (sizeof (klog_record) == KLOG_MAX_RECORD);

// Early single-CPU initialization before global threads or allocators exist.
void klog_init_early () noexcept;

// Start the background console dumper thread once the scheduler is online.
void klog_start_dumper () noexcept;

// Enter panic bypass mode: stops asynchronous wakeups and routes subsequent
// writes directly to console_write_panic ().
void klog_panic_enter () noexcept;

// Returns true once klog_panic_enter () has been called.
[[nodiscard]] bool klog_in_panic () noexcept;

// Core logging entry points (callable from any execution context).
void klog_printf (log_level level, const char *fmt, ...)
    __attribute__ ((__format__ (__printf__, 2, 3)));
void klog_vprintf (log_level level, const char *fmt, va_list ap);
lx_status_t klog_write (log_level level, ktl::string_view msg) noexcept;

// Reads the next record at or after `cursor_seq` into `out` and advances
// `cursor_seq`.  If the reader was lapped, advances `cursor_seq` to the oldest
// available record and stores the skipped count in `*dropped_out` (if non-null).
// Returns LX_OK on success or LX_ERR_SHOULD_WAIT when caught up.
[[nodiscard]] lx_status_t klog_read_next (uint64_t &cursor_seq,
                                          klog_record *out,
                                          uint64_t *dropped_out) noexcept;

// Returns the next sequence number to be assigned (current write frontier).
[[nodiscard]] uint64_t klog_next_seq () noexcept;

// Runtime console verbosity threshold (records are still retained in the ring).
void klog_set_console_level (log_level max_level) noexcept;
[[nodiscard]] log_level klog_get_console_level () noexcept;

// Optional per-file subsystem prefix, e.g. `#define KLOG_TAG "pmm: "`.
#ifndef KLOG_TAG
#define KLOG_TAG ""
#endif

#define KLOG_EMERG(fmt, ...)                                                  \
  klog_printf (log_level::EMERG, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_ERR(fmt, ...)                                                    \
  klog_printf (log_level::ERR, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_WARN(fmt, ...)                                                   \
  klog_printf (log_level::WARN, KLOG_TAG fmt, ##__VA_ARGS__)
#define KLOG_INFO(fmt, ...)                                                   \
  klog_printf (log_level::INFO, KLOG_TAG fmt, ##__VA_ARGS__)

#ifdef CONFIG_DEBUG_KERNEL
#define KLOG_DEBUG(fmt, ...)                                                  \
  klog_printf (log_level::DEBUG, KLOG_TAG fmt, ##__VA_ARGS__)
#else
#define KLOG_DEBUG(fmt, ...) ((void)0)
#endif

#endif // LUME_KLOG_H
