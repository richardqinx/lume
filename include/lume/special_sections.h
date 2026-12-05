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
 * Adapted from Fuchsia Zircon's lib/special-sections/special-sections.h (MIT
 * license).
 */
// Attribute macro for placing variables into packed linker special sections.

#ifndef LUME_SPECIAL_SECTIONS_H
#define LUME_SPECIAL_SECTIONS_H

// Places a variable definition into the named linker section with exact
// `alignof (type)` alignment (preventing compiler over-alignment or ASan
// redzones from breaking contiguous array iteration across the section) and
// marks it used/retained so LTO and linker GC do not drop it.
#ifdef __clang__
#define SPECIAL_SECTION(name, type)                                           \
  alignas (type) [[gnu::used, gnu::retain, gnu::section (name),               \
                   clang::no_sanitize ("address")]]
#else
#define SPECIAL_SECTION(name, type)                                           \
  alignas (type) [[gnu::used, gnu::retain, gnu::section (name)]]
#endif

#endif // LUME_SPECIAL_SECTIONS_H
