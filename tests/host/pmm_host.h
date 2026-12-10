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

// Pthread wait handoff and disjoint mmap RAM for production allocator tests.

#ifndef TESTS_HOST_PMM_HOST_H
#define TESTS_HOST_PMM_HOST_H

#include <uvm/pmm.h>

#include <ktl/span.h>

// One host-owned mapping and its simulated physical half-open RAM interval.
// Mapping identity is immutable between host initialization and shutdown.
struct pmm_host_segment
{
  paddr_t base{ 0 };
  size_t size = 0;
  void *mapping = nullptr;
};

// Single-threaded setup; allocates RAM, prepares tasks, binds CPU zero, and
// resets PMM. Returns NO_MEMORY on mmap failure after cleaning partial setup.
[[nodiscard]] lx_status_t pmm_host_init () noexcept;

// Single-threaded teardown after all workers have joined and PMM is detached.
void pmm_host_shutdown () noexcept;

// Returns the initialized segment view; valid until host shutdown.
[[nodiscard]] ktl::span<const pmm_host_segment> pmm_host_segments () noexcept;

// Adds host segments to a boot map before finalization; propagates add errors.
[[nodiscard]] lx_status_t pmm_host_add_ram (pmm_boot_map &map) noexcept;

// Bind a worker to an idle simulated CPU; one pthread owns each CPU at a time.
// The caller must serialize ownership transfers and run with preempt_count 0.
void pmm_host_bind_cpu (cpu_id_t id) noexcept;

// Publish OFFLINE and unbind the current worker after exiting all critical
// sections. Callers drain their per-CPU magazines before an ownership
// transfer.
void pmm_host_leave_cpu () noexcept;

#endif // TESTS_HOST_PMM_HOST_H
