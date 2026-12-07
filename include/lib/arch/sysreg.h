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
// Copyright 2021 The Fuchsia Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef LIB_ARCH_SYSREG_H
#define LIB_ARCH_SYSREG_H

#include <lib/arch/hwreg.h>
#include <ktl/utility.h>
#include <lume/assert.h>

#include <stdint.h>
#include <ktl/type_traits.h>

namespace arch
{

// Each system register is identified by an unique "register tag" type.  This
// serves as a template argument for specializations for the hardware access.
// It also defines a static method get() that returns an hwreg::register_addr
// derived object representing the register.  The register tag type can be the
// hwreg::register_base derived type defining the register's layout itself, if
// there is only one register with that layout.  Or it can be an empty struct
// type with only the get() method calling a layout type's get() method, if
// multiple distinct system registers use the same layout.
//
// Various <lib/arch/*/*.h> headers define particular register types.  They
// include this header and then use the ARCH_*_SYSREG macro to associate each
// system register tag type they define with its assembly register name.

// Ideally this would be a template parameterized by a constexpr string.  But
// the intrinsics and __asm__ syntax require actual string literals and don't
// accept equivalent constant expressions.  So macros are the only option.

// arch::sys_reg() is an object used to access system registers.  It's always an
// empty object, so it can be constructed afresh for each use.  Other classes
// can be defined for testing with the same object API.
class sys_reg
{
public:
  // This returns an hwreg "IO provider" pointer that can be passed to
  // read_from() and write_to() methods to access the register identified
  // by register_tag.
  template <class register_tag>
  auto *
  io ()
  {
    return &IO<register_tag>;
  }

  // This is a shorthand for reading the register into an hwreg::register_addr
  // object as returned by register_tag::get().
  template <class register_tag>
  auto
  read ()
  {
    return register_tag::get ().read_from (io<register_tag> ());
  }

  // This is a shorthand for doing read(), some modifications, and then writing
  // back.  The argument is called with a mutable reference to the object as
  // returned by read<register_tag>().  That object is also returned so it can
  // be used for additional fluent calls.
  template <class register_tag, typename T>
  auto
  modify (T &&mutate)
  {
    auto reg = read<register_tag> ();
    ktl::forward<T> (mutate) (reg);
    return reg.write_to (io<register_tag> ());
  }

  // This is a shorthand for writing a register value from an existing
  // hwreg::register_addr object.  It returns the object (or reference) passed
  // after writing it back to the system register so it can be used for
  // additional fluent calls.
  template <class register_tag, typename T>
  decltype (auto)
  write (T &&reg)
  {
    // Note this uses a separate return statement rather than returning what
    // write_to returns, which is a reference.  It returns the argument as
    // passed in whatever value category that was.
    reg.write_to (io<register_tag> ());
    return ktl::forward<T> (reg);
  }

  // write<register_tag> can also be called with a plain integer value to
  // clobber the register with that value like register_tag::get().from_value()
  // before writing it.  It returns the hwreg::register_addr object by value.
  template <class register_tag>
  auto
  write (typename register_tag::value_type value)
  {
    auto reg = register_tag::get ().from_value (value);
    reg.write_to (io<register_tag> ());
    return reg;
  }

private:
  // Each tag type gets a distinct io_provider type that uses write_register and
  // read_register specializations, an empty object just used for its type.
  template <class register_tag> struct io_provider
  {
    using value_type = typename register_tag::value_type;
    static_assert (sizeof (value_type) == sizeof (uint64_t)
                   || sizeof (value_type) == sizeof (uint32_t));

    template <typename IntType>
    void
    write (IntType value, uint32_t offset = 0) const
    {
      static_assert (sizeof (IntType) == sizeof (value_type));
      LX_DEBUG_ASSERT (offset == 0);
      write_register<register_tag> (value);
    }

    template <typename IntType>
    IntType
    read (uint32_t offset = 0) const
    {
      static_assert (sizeof (IntType) == sizeof (value_type));
      LX_DEBUG_ASSERT (offset == 0);
      return read_register<register_tag> ();
    }
  };

  // There is just one canonical instance of each io_provider type, since there
  // is no actual object.
  template <class register_tag>
  static constexpr io_provider<register_tag> IO{};

  // The ARCH_*_SYSREG macros define specializations of these that do each
  // specific hardware register access.

  template <class register_tag>
  static void write_register (typename register_tag::value_type)
  {
    static_assert (
        !ktl::is_same_v<register_tag, register_tag>,
        "missing ARCH_*_SYSREG() for arch::SysReg()::Io<...>() use");
  }

  template <class register_tag>
  static typename register_tag::value_type
  read_register ()
  {
    static_assert (
        !ktl::is_same_v<register_tag, register_tag>,
        "missing ARCH_*_SYSREG() for arch::SysReg()::Io<...>() use");
    return {};
  }
};

// <lib/arch/x86/*.h> headers use this to declare x86 system registers.
// register_tag is an unique C++ type that has a static get() method.
// RegisterName is a string literal of the assembly name for the register
// without the leading '%'.
//
// When compiling for x86, this makes arch::sys_reg()::io<register_tag>() and
// arch::sys_reg()::read<register_tag>() available.  It does nothing at all when
// compiling for other machines.
//
// For example:
//   ARCH_X86_SYSREG(X86Cr0, "cr0");
//   ARCH_X86_SYSREG(X86Db0, "db0");
//
#if defined(__x86_64__) || defined(__i386__)
#define ARCH_X86_SYSREG(register_tag, RegisterName)                           \
  template <>                                                                 \
  inline void sys_reg::write_register<register_tag> (                         \
      typename register_tag::value_type value)                                \
  {                                                                           \
    __asm__ volatile ("mov %0, %%" RegisterName                               \
                      :                                                       \
                      : "r"(static_cast<uintptr_t> (value)));                 \
  }                                                                           \
  template <>                                                                 \
  typename register_tag::value_type inline sys_reg::read_register<            \
      register_tag> ()                                                        \
  {                                                                           \
    uintptr_t value;                                                          \
    __asm__ volatile ("mov %%" RegisterName ", %0" : "=r"(value));            \
    return static_cast<register_tag::value_type> (value);                     \
  }                                                                           \
  class sys_reg
#else
// These are not callable and will cause a compilation failure if used.
#define ARCH_X86_SYSREG(register_tag, RegisterName) class sys_reg
#endif

// <lib/arch/riscv64/*.h> headers use this to declare RISC-V CSRs.
// register_tag is an unique C++ type that has a static get() method.
// RegisterName is a string literal of the assembly name for the CSR.
//
// When compiling for RISC-V, this makes arch::sys_reg()::io<register_tag>()
// and arch::sys_reg()::read<register_tag>() available.  It does nothing at all
// when compiling for other machines.
//
// For example:
//   ARCH_RISCV64_SYSREG(Stvec, "stvec");
//   ARCH_RISCV64_SYSREG(Sstatus, "status");
//
#ifdef __riscv
#define ARCH_RISCV64_SYSREG(register_tag, RegisterName)                       \
  template <>                                                                 \
  inline void sys_reg::write_register<register_tag> (                         \
      typename register_tag::value_type value)                                \
  {                                                                           \
    __asm__ volatile ("csrw " RegisterName ", %0"                             \
                      :                                                       \
                      : "JKr"(static_cast<uint64_t> (value)));                \
  }                                                                           \
  template <>                                                                 \
  inline typename register_tag::value_type                                    \
  sys_reg::read_register<register_tag> ()                                     \
  {                                                                           \
    uint64_t value;                                                           \
    __asm__ volatile ("csrr %0, " RegisterName : "=r"(value));                \
    return value;                                                             \
  }                                                                           \
  class sys_reg
// The extra incomplete redeclaration just consumes a semicolon in the macro.
#else
// These are not callable and will cause a compilation failure if used.
#define ARCH_RISCV64_SYSREG(register_tag, RegisterName) class sys_reg
#endif

// arch::sys_reg_base provides a shorthand for defining register types.  The
// standard boilerplate of `struct T : public hwreg::register_base<T, uint64_t>`
// is replaced with `struct T : public arch::sys_reg_base<T>`.  This provides the
// get() method automatically.  It also provides Read, Modify, and Write
// methods that can be called directly in code that isn't trying to be mockable
// with a testing object other than arch::sys_reg().
//
// Multiple registers with the same layout type are handled by defining the
// layout type with arch::sys_reg_derived_base<LT> and then defining separate
// register tag types using `struct T : public arch::sys_reg_derived<T, LT> {};`.

template <class register_type, typename IntType = uint64_t>
class sys_reg_derived_base
    : public hwreg::register_base<register_type, IntType, enable_printer>
{
public:
  using self_type = register_type;
  using value_type = IntType;

  static auto
  get ()
  {
    return hwreg::register_addr<register_type> (0);
  }
};

template <class register_tag, class register_type>
struct sys_reg_derived : public register_type
{
  static auto
  read ()
  {
    return sys_reg ().read<register_tag> ();
  }

  template <typename T>
  static auto
  modify (T &&mutate)
  {
    return sys_reg ().modify<register_tag> (ktl::forward<T> (mutate));
  }

  template <typename T>
  static auto
  write (T &&arg)
  {
    return sys_reg ().write<register_tag> (ktl::forward<T> (arg));
  }

  void
  write ()
  {
    sys_reg ().write<register_tag> (*this);
  }
};

template <class register_tag, typename IntType = uint64_t>
using sys_reg_base
    = sys_reg_derived<register_tag,
                      sys_reg_derived_base<register_tag, IntType>>;

} // namespace arch

#endif // LIB_ARCH_SYSREG_H
