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
// Copyright 2020 The Fuchsia Authors
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#ifndef LIB_ARCH_X86_TARGET_X86_BOOT_CPUID_H
#define LIB_ARCH_X86_TARGET_X86_BOOT_CPUID_H

#include <lib/arch/x86/cpuid.h>
#include <lume/special_sections.h>

// Easy access to CPUID results collected for the boot CPU at boot time.
//
// NOTE: This header is available in contexts other than x86 Lume code,
// but the functions declared here are only defined for x86 Lume code.
// For example, parameterized templates might use boot_cpuid_io as a default
// template argument but also be usable in host unit test code when
// a different template argument is supplied.
//
// See <lib/arch/x86/cpuid.h> for the definitions of various types representing
// particular CPUID data.  For any type T among those types, using boot_cpuid<T>
// in a program automatically causes the initialize_boot_cpuid() function called
// from assembly at early startup to pre-populate the data that boot_cpuid<T>
// will return.  These are "free" inline calls that just extract the bits using
// `hwreg`-style accessors from pre-populated hidden global variables.  e.g.
// ```
// bool have_avx = arch::boot_cpuid<arch::cpuid_feature_flags_c>().avx();
// ```
// This will boil down into `... = (_hidden_global_[2] & constant_mask) != 0;`.
//
// The initialize_boot_cpuid() call can be made early on from assembly code to
// populate the data.  That function requires only the basic machine stack for
// its call and return, and doesn't need the full C++ ABI to be available yet.

#include <ktl/type_traits.h>

namespace arch
{

namespace internal
{

// These are referenced from assembly code and so they need unmangled names
// that are tolerable to use from assembly.
extern "C" [[gnu::visibility ("hidden")]] cpuid_io g_boot_cpuid0,
    g_boot_cpuid_hyp0, g_boot_cpuid_ext0, g_boot_cpuid_feature,
    g_boot_cpuid_extf;

} // namespace internal

// A "CPUID I/O provider", boot_cpuid_io's methods are expected to be
// instantiated by "CPUID value types", defined in <lib/arch/x86/cpuid.h>.
//
// `boot_cpuid_io<T>{}.get()` returns a `const arch::cpuid_io*` that can be used
// with the `hwreg` objects from `T::get()`. initialize_boot_cpuid() fills in
// the data for all the instantiations linked in.
//
// This template can be used as a parameter for template functions, e.g.
// `arch::get_vendor(boot_cpuid_io{})`.
class boot_cpuid_io
{
public:
  // Most often just get<Type> is used instead to reach a particular (sub)leaf.
  // Multiple different CpuidValue types reach the same (sub)leaf, usually one
  // type for each of the four registers.
  template <typename CpuidValue>
  const cpuid_io *
  get () const
  {
    return get_leaf<CpuidValue::LEAF, CpuidValue::SUBLEAF> ();
  }

  // Convenience accessor for the common case.
  template <typename CpuidValue>
  auto
  read () const
  {
    return CpuidValue::get ().read_from (get<CpuidValue> ());
  }

private:
  // One of these is emitted in the BootCpuidLeaf special RODATA section for
  // each instantiation of get_leaf<Leaf, Subleaf>.  initialize_boot_cpuid scans
  // the section and fills in the corresponding cpuid_io items in data sections.
  struct boot_cpuid_leaf
  {
    uint32_t leaf, subleaf; // CPUID instruction arguments.

#if defined(__ELF__)

    // This is an offset from the start of this BootCpuidLeaf object to the
    // cpuid_io variable holding the corresponding data to be filled in by
    // initialize_boot_cpuid.
    int32_t offset;

#elif defined(__PE_COFF__)

    // This is just a direct pointer, dynamically relocated before startup.
    cpuid_io *data;

#endif // __PE_COFF__
  };

  // These ensure assumptions made by the initialize_boot_cpuid assembly code.
#if defined(__ELF__)
  static_assert (alignof (boot_cpuid_leaf) == alignof (uint32_t));
  static_assert (sizeof (boot_cpuid_leaf) == sizeof (uint32_t[3]));
#elif defined(__PE_COFF__)
  static_assert (alignof (boot_cpuid_leaf) == alignof (cpuid_io *));
  static_assert (sizeof (boot_cpuid_leaf)
                 == sizeof (uint32_t[2]) + sizeof (void *));
#endif // __PE_COFF__
  static_assert (alignof (cpuid_io) == alignof (uint32_t));
  static_assert (sizeof (cpuid_io) == sizeof (uint32_t[4]));
  static_assert (ktl::is_same_v<decltype (cpuid_io{}.m_values), uint32_t[4]>);

  // This gets instantiated for each get_leaf<Leaf, Subleaf> instantiation.
  // Explicit specializations can instead yield a constexpr cpuid_io& that
  // aliases a named cpuid_io object usable from assembly code.
  template <uint32_t Leaf, uint32_t Subleaf = 0>
  [[gnu::visibility ("hidden")]] static inline cpuid_io g_cpuid_io = {};

#if defined(__ELF__)

  // This really just returns &g_cpuid_io<Leaf, Subleaf> and can be inlined away
  // as that.  But it also emits the BootCpuidLeaf metadata on the side.
  template <uint32_t Leaf, uint32_t Subleaf = 0>
  [[gnu::const]] const cpuid_io *
  get_leaf () const
  {
    // There is no way to form a C++ constinit initializer (aka C initializer)
    // value that has a PIC-friendly offset like this.  But it can be done in
    // assembly easily enough.  Since this function may be inlined in multiple
    // places, it needs to ensure only one BootCpuidLeaf entry is emitted for
    // the leaf/subleaf pair.  This is accomplished by placing the fragment of
    // the BootCpuidLeaf section into a COMDAT group keyed by the symbol for
    // g_cpuid_io<Leaf, Subleaf>.  Since that is separately COMDAT'd there will
    // be exactly one data slot, and exactly one metadata slot pointing to it.
    // As this can be inlined multiple times in the same translation unit, it
    // explicitly avoids emitting the same COMDAT section data twice since
    // that would just collect into a single longer BootCpuidLeaf section
    // repeating the same entry multiple times.  The SHF_GNU_RETAIN (R) flag
    // is important here to prevent linker GC removal of the section, as
    // nothing else refers to it.
    __asm__ volatile (
        R"""(
        .ifndef BootCpuidLeaf.%c[data]
          .pushsection BootCpuidLeaf, "aGR", %%progbits, %c[data], comdat
          .type BootCpuidLeaf.%c[data], %%object
          BootCpuidLeaf.%c[data]:
            .int %c[leaf], %c[subleaf], %c[data] - BootCpuidLeaf.%c[data]
          .size BootCpuidLeaf.%c[data], 12
          .popsection
        .endif
        )"""
        :
        : [leaf] "i"(Leaf), [subleaf] "i"(Subleaf),
          [data] "i"(&g_cpuid_io<Leaf, Subleaf>));
    return &g_cpuid_io<Leaf, Subleaf>;
  }

#elif defined(__PE_COFF__)
  // We don't know how to do the same trick for other formats.  PE-COFF (for
  // UEFI) has equivalent COMDAT-like features but there is no assembler
  // syntax like .pushsection, only .section, so it can't really be used
  // inside inline __asm__.  However, it also does dynamic relocation before
  // startup so PIC-friendliness isn't really required.

  template <uint32_t Leaf, uint32_t Subleaf = 0>
  [[gnu::const]] const cpuid_io *
  get_leaf () const
  {
    // Even though it's always just &g_cpuid_io<Leaf, Subleaf>, do the runtime
    // indirection as a means of ensuring BOOT_CPUID_LEAF stays live at link
    // time, since there is no [[gnu::retain]] for PE-COFF,
    return BOOT_CPUID_LEAF<Leaf, Subleaf>.data;
  }

  // Directly emit the metadata into the special section, complete with
  // dynamically-relocated pointer to the data.
  template <uint32_t Leaf, uint32_t Subleaf>
  SPECIAL_SECTION ("BootCpuidLeaf", boot_cpuid_leaf)
  static inline const boot_cpuid_leaf BOOT_CPUID_LEAF
      = {.leaf = Leaf,
         .subleaf = Subleaf,
         .data = &g_cpuid_io<Leaf, Subleaf> };

#endif // __PE_COFF__
};

// Call this once early in startup, before any uses of arch::BootCpuIdIo.  It
// initializes all the cpuid_io values in link map by using the CPUID
// instruction.  See below for implementation details.
extern "C" void initialize_boot_cpuid ();

// Convenient accessor for boot_cpuid_io data, e.g.
// ```
// bool have_avx = arch::boot_cpuid<arch::cpuid_feature_flags_c>().avx();
// ```
template <typename CpuidValue>
inline auto
boot_cpuid ()
{
  return CpuidValue::get ().read_from (boot_cpuid_io{}.get<CpuidValue> ());
}

// Whether the leaf assosiated with a CPUID value type is supported, according
// to boot_cpuid_io.
template <typename CpuidValue>
inline bool
boot_cpuid_supports ()
{
  return cpuid_supports<CpuidValue> (boot_cpuid_io{});
}

// Explicit specializations for types used from assembly make it possible
// to give them unmangled (extern "C") names that are usable from assembly.

template <>
inline constexpr cpuid_io
    &boot_cpuid_io::g_cpuid_io<cpuid_feature_flags_c::LEAF>
    = internal::g_boot_cpuid_feature;

template <>
inline constexpr cpuid_io
    &boot_cpuid_io::g_cpuid_io<cpuid_extended_feature_flags_b::LEAF>
    = internal::g_boot_cpuid_extf;

// Those two above were defined with assembly-friendly names, but have
// standard metadata to get them initialized by initialize_boot_cpuid only if
// they're linked in.  These three are always specially initialized by
// initialize_boot_cpuid and don't need any metadata.

template <>
inline const cpuid_io *
boot_cpuid_io::get_leaf<cpuid_maximum_leaf::LEAF> () const
{
  return &internal::g_boot_cpuid0;
}

template <>
inline const cpuid_io *
boot_cpuid_io::get_leaf<cpuid_maximum_hypervisor_leaf::LEAF> () const
{
  return &internal::g_boot_cpuid_hyp0;
}

template <>
inline const cpuid_io *
boot_cpuid_io::get_leaf<cpuid_maximum_extended_leaf::LEAF> () const
{
  return &internal::g_boot_cpuid_ext0;
}

template <>
inline constexpr cpuid_io &boot_cpuid_io::g_cpuid_io<cpuid_maximum_leaf::LEAF>
    = internal::g_boot_cpuid0;

template <>
inline constexpr cpuid_io
    &boot_cpuid_io::g_cpuid_io<cpuid_maximum_hypervisor_leaf::LEAF>
    = internal::g_boot_cpuid_hyp0;

template <>
inline constexpr cpuid_io
    &boot_cpuid_io::g_cpuid_io<cpuid_maximum_extended_leaf::LEAF>
    = internal::g_boot_cpuid_ext0;

} // namespace arch

#endif // LIB_ARCH_X86_TARGET_X86_BOOT_CPUID_H
