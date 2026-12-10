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
 * Adapted from Fuchsia Zircon's lib/mmio-ptr/mmio-ptr.h (BSD-style license).
 */
// Safe MMIO pointer qualifier and architecture-specific accessors.

#ifndef MMIO_PTR_MMIO_PTR_H
#define MMIO_PTR_MMIO_PTR_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifndef MMIO_PTR_NONNULL
#define MMIO_PTR_NONNULL(args) __attribute__ ((nonnull args))
#endif

// Low-level API for reading and writing Memory-Mapped I/O buffers.
//
// The MMIO_PTR qualifier marks pointers to MMIO memory rather than normal RAM.
// Under Clang, direct dereference, subscripting, or member access on an
// MMIO_PTR pointer is rejected at compile time; access must go through
// mmio_read* / mmio_write* (or the C++ mmio_read / mmio_write overloads).
//
// Example:
//   MMIO_PTR volatile uint32_t *reg = ...;
//   uint32_t v = mmio_read32 (reg);
//   mmio_write32 (v | 1u, reg);
//
// The qualifier can precede or follow the pointed-to type; these are equal:
//   MMIO_PTR const uint8_t *buffer;
//   const MMIO_PTR uint8_t *buffer2;
//   const uint8_t MMIO_PTR *buffer3;
//
// Direct access such as `value = *buffer` diagnoses a noderef violation under
// Clang. Use `value = mmio_read8 (buffer)` instead. C++ overloads retain
// pointer arguments: forming a reference would itself dereference a noderef
// pointer, even when a reference might normally express non-nullability.
// The address-space number is arbitrary; it only needs to be distinct from
// other address-space qualifiers in this program. GCC does not implement the
// qualifier checks here, so MMIO_PTR expands to nothing with GCC.
#ifdef __clang__
#define MMIO_PTR __attribute__ ((noderef, address_space (100)))
#else
#define MMIO_PTR
#endif

#ifdef __aarch64__

// Linux/ARM64 KVM does not emulate writeback forms of MMIO loads/stores. Such
// forms need software assistance from the hypervisor, and a compiler may
// otherwise select them. Inline assembly forces non-writeback accesses to
// minimize the demands on the hypervisor.

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write8 (uint8_t data, MMIO_PTR volatile uint8_t *buffer)
{
  __asm__ volatile ("strb %w1, %0"
                    : "=m"(*(volatile uint8_t *)buffer)
                    : "r"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write16 (uint16_t data, MMIO_PTR volatile uint16_t *buffer)
{
  __asm__ volatile ("strh %w1, %0"
                    : "=m"(*(volatile uint16_t *)buffer)
                    : "r"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write32 (uint32_t data, MMIO_PTR volatile uint32_t *buffer)
{
  __asm__ volatile ("str %w1, %0"
                    : "=m"(*(volatile uint32_t *)buffer)
                    : "r"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write64 (uint64_t data, MMIO_PTR volatile uint64_t *buffer)
{
  __asm__ volatile ("str %1, %0"
                    : "=m"(*(volatile uint64_t *)buffer)
                    : "r"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((1))
static inline uint8_t
mmio_read8 (MMIO_PTR const volatile uint8_t *buffer)
{
  uint8_t data;
  __asm__ volatile ("ldrb %w0, %1"
                    : "=r"(data)
                    : "m"(*(const volatile uint8_t *)buffer)
                    : "memory");
  return data;
}

MMIO_PTR_NONNULL ((1))
static inline uint16_t
mmio_read16 (MMIO_PTR const volatile uint16_t *buffer)
{
  uint16_t data;
  __asm__ volatile ("ldrh %w0, %1"
                    : "=r"(data)
                    : "m"(*(const volatile uint16_t *)buffer)
                    : "memory");
  return data;
}

MMIO_PTR_NONNULL ((1))
static inline uint32_t
mmio_read32 (MMIO_PTR const volatile uint32_t *buffer)
{
  // %w0 selects the 32-bit register, which should clear its upper half. Buggy
  // hypervisors or secure monitors have left the upper bits intact. A uint32_t
  // output would let the compiler assume those bits were already zero and omit
  // widening in callers. A uint64_t output instead leaves
  // those bits unknown to the compiler; the explicit narrowing on return
  // masks them off, often for free through a later move from w<n>.
  uint64_t data;
  __asm__ volatile ("ldr %w0, %1"
                    : "=r"(data)
                    : "m"(*(const volatile uint32_t *)buffer)
                    : "memory");
  return (uint32_t)data;
}

MMIO_PTR_NONNULL ((1))
static inline uint64_t
mmio_read64 (MMIO_PTR const volatile uint64_t *buffer)
{
  uint64_t data;
  __asm__ volatile ("ldr %0, %1"
                    : "=r"(data)
                    : "m"(*(const volatile uint64_t *)buffer)
                    : "memory");
  return data;
}

#elif defined(__x86_64__) || defined(__i386__)

// Some Linux/x86 KVM versions cannot emulate MMIO stores from vector
// registers. Inline assembly restricts accesses to simple integer mov
// instructions, rather than allowing the compiler to choose vector stores.

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write8 (uint8_t data, MMIO_PTR volatile uint8_t *buffer)
{
  __asm__ volatile ("movb %1, %0"
                    : "=m"(*(volatile uint8_t *)buffer)
                    : "ir"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write16 (uint16_t data, MMIO_PTR volatile uint16_t *buffer)
{
  __asm__ volatile ("movw %1, %0"
                    : "=m"(*(volatile uint16_t *)buffer)
                    : "ir"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write32 (uint32_t data, MMIO_PTR volatile uint32_t *buffer)
{
  __asm__ volatile ("movl %1, %0"
                    : "=m"(*(volatile uint32_t *)buffer)
                    : "ir"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((1))
static inline uint8_t
mmio_read8 (MMIO_PTR const volatile uint8_t *buffer)
{
  uint8_t data;
  __asm__ volatile ("movb %1, %0"
                    : "=r"(data)
                    : "m"(*(const volatile uint8_t *)buffer)
                    : "memory");
  return data;
}

MMIO_PTR_NONNULL ((1))
static inline uint16_t
mmio_read16 (MMIO_PTR const volatile uint16_t *buffer)
{
  uint16_t data;
  __asm__ volatile ("movw %1, %0"
                    : "=r"(data)
                    : "m"(*(const volatile uint16_t *)buffer)
                    : "memory");
  return data;
}

MMIO_PTR_NONNULL ((1))
static inline uint32_t
mmio_read32 (MMIO_PTR const volatile uint32_t *buffer)
{
  uint32_t data;
  __asm__ volatile ("movl %1, %0"
                    : "=r"(data)
                    : "m"(*(const volatile uint32_t *)buffer)
                    : "memory");
  return data;
}

#ifdef __x86_64__
MMIO_PTR_NONNULL ((2))
static inline void
mmio_write64 (uint64_t data, MMIO_PTR volatile uint64_t *buffer)
{
  __asm__ volatile ("movq %1, %0"
                    : "=m"(*(volatile uint64_t *)buffer)
                    : "er"(data)
                    : "memory");
}

MMIO_PTR_NONNULL ((1))
static inline uint64_t
mmio_read64 (MMIO_PTR const volatile uint64_t *buffer)
{
  uint64_t data;
  __asm__ volatile ("movq %1, %0"
                    : "=r"(data)
                    : "m"(*(const volatile uint64_t *)buffer)
                    : "memory");
  return data;
}
#endif // __x86_64__

#elif defined(__riscv)

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write8 (uint8_t data, MMIO_PTR volatile uint8_t *buffer)
{
  *(volatile uint8_t *)buffer = data;
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write16 (uint16_t data, MMIO_PTR volatile uint16_t *buffer)
{
  *(volatile uint16_t *)buffer = data;
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write32 (uint32_t data, MMIO_PTR volatile uint32_t *buffer)
{
  *(volatile uint32_t *)buffer = data;
}

MMIO_PTR_NONNULL ((2))
static inline void
mmio_write64 (uint64_t data, MMIO_PTR volatile uint64_t *buffer)
{
  *(volatile uint64_t *)buffer = data;
}

MMIO_PTR_NONNULL ((1))
static inline uint8_t
mmio_read8 (MMIO_PTR const volatile uint8_t *buffer)
{
  return *(const volatile uint8_t *)buffer;
}

MMIO_PTR_NONNULL ((1))
static inline uint16_t
mmio_read16 (MMIO_PTR const volatile uint16_t *buffer)
{
  return *(const volatile uint16_t *)buffer;
}

MMIO_PTR_NONNULL ((1))
static inline uint32_t
mmio_read32 (MMIO_PTR const volatile uint32_t *buffer)
{
  return *(const volatile uint32_t *)buffer;
}

MMIO_PTR_NONNULL ((1))
static inline uint64_t
mmio_read64 (MMIO_PTR const volatile uint64_t *buffer)
{
  return *(const volatile uint64_t *)buffer;
}

#else
#error "Unsupported architecture for mmio-ptr"
#endif

// Bulk memcpy-style transfers to/from device memory (e.g., on-device RAM/ROM).
// These functions do NOT guarantee a specific access width and must not be
// used to access width-sensitive MMIO register banks.
MMIO_PTR_NONNULL ((1, 2))
static inline void
mmio_write_buffer (MMIO_PTR volatile void *mmio, const void *source,
                   size_t size)
{
#ifdef _LP64
  const size_t word_size = sizeof (uint64_t);
#else
  const size_t word_size = sizeof (uint32_t);
#endif
  uintptr_t mmio_ptr = (uintptr_t)mmio;
  uintptr_t source_ptr = (uintptr_t)source;

  while (size > 0 && (mmio_ptr & (word_size - 1)) != 0)
    {
      mmio_write8 (*((const uint8_t *)source_ptr),
                   (MMIO_PTR volatile uint8_t *)mmio_ptr);
      mmio_ptr += 1;
      source_ptr += 1;
      size -= 1;
    }

  while (size >= word_size)
    {
#ifdef _LP64
      uint64_t tmp;
      memcpy (&tmp, (const void *)source_ptr, sizeof (tmp));
      mmio_write64 (tmp, (MMIO_PTR volatile uint64_t *)mmio_ptr);
#else
      uint32_t tmp;
      memcpy (&tmp, (const void *)source_ptr, sizeof (tmp));
      mmio_write32 (tmp, (MMIO_PTR volatile uint32_t *)mmio_ptr);
#endif
      mmio_ptr += word_size;
      source_ptr += word_size;
      size -= word_size;
    }

  while (size > 0)
    {
      mmio_write8 (*((const uint8_t *)source_ptr),
                   (MMIO_PTR volatile uint8_t *)mmio_ptr);
      mmio_ptr += 1;
      source_ptr += 1;
      size -= 1;
    }
}

MMIO_PTR_NONNULL ((1, 2))
static inline void
mmio_read_buffer (void *dest, MMIO_PTR const volatile void *mmio, size_t size)
{
#ifdef _LP64
  const size_t word_size = sizeof (uint64_t);
#else
  const size_t word_size = sizeof (uint32_t);
#endif
  uintptr_t dest_ptr = (uintptr_t)dest;
  uintptr_t mmio_ptr = (uintptr_t)mmio;

  while (size > 0 && (mmio_ptr & (word_size - 1)) != 0)
    {
      *((uint8_t *)dest_ptr)
          = mmio_read8 ((MMIO_PTR const volatile uint8_t *)mmio_ptr);
      dest_ptr += 1;
      mmio_ptr += 1;
      size -= 1;
    }

  while (size >= word_size)
    {
#ifdef _LP64
      uint64_t tmp
          = mmio_read64 ((MMIO_PTR const volatile uint64_t *)mmio_ptr);
      memcpy ((void *)dest_ptr, &tmp, sizeof (tmp));
#else
      uint32_t tmp
          = mmio_read32 ((MMIO_PTR const volatile uint32_t *)mmio_ptr);
      memcpy ((void *)dest_ptr, &tmp, sizeof (tmp));
#endif
      dest_ptr += word_size;
      mmio_ptr += word_size;
      size -= word_size;
    }

  while (size > 0)
    {
      *((uint8_t *)dest_ptr)
          = mmio_read8 ((MMIO_PTR const volatile uint8_t *)mmio_ptr);
      dest_ptr += 1;
      mmio_ptr += 1;
      size -= 1;
    }
}

#ifdef __cplusplus

MMIO_PTR_NONNULL ((2))
inline void
mmio_write (uint8_t data, MMIO_PTR volatile uint8_t *buffer)
{
  mmio_write8 (data, buffer);
}

MMIO_PTR_NONNULL ((2))
inline void
mmio_write (uint16_t data, MMIO_PTR volatile uint16_t *buffer)
{
  mmio_write16 (data, buffer);
}

MMIO_PTR_NONNULL ((2))
inline void
mmio_write (uint32_t data, MMIO_PTR volatile uint32_t *buffer)
{
  mmio_write32 (data, buffer);
}

MMIO_PTR_NONNULL ((1))
inline uint8_t
mmio_read (MMIO_PTR const volatile uint8_t *buffer)
{
  return mmio_read8 (buffer);
}

MMIO_PTR_NONNULL ((1))
inline uint16_t
mmio_read (MMIO_PTR const volatile uint16_t *buffer)
{
  return mmio_read16 (buffer);
}

MMIO_PTR_NONNULL ((1))
inline uint32_t
mmio_read (MMIO_PTR const volatile uint32_t *buffer)
{
  return mmio_read32 (buffer);
}

#ifdef _LP64
MMIO_PTR_NONNULL ((2))
inline void
mmio_write (uint64_t data, MMIO_PTR volatile uint64_t *buffer)
{
  mmio_write64 (data, buffer);
}

MMIO_PTR_NONNULL ((1))
inline uint64_t
mmio_read (MMIO_PTR const volatile uint64_t *buffer)
{
  return mmio_read64 (buffer);
}
#endif // _LP64

#endif // __cplusplus

#endif // MMIO_PTR_MMIO_PTR_H
