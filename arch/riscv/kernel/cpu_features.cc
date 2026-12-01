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
// RISC-V ISA string parser, vendor identification, and system capability
// aggregation.

#include <asm/cpu_features.h>
#include <ktl/algorithm.h>

namespace
{

constexpr uint64_t VENDOR_SIFIVE = 0x489;
constexpr uint64_t VENDOR_THEAD = 0x5b7;
constexpr uint64_t SIFIVE_ARCH_7SERIES = 0x8000000000000007ULL;

struct ext_entry
{
  ktl::string_view name;
  riscv_feature feature;
};

constexpr ext_entry MULTI_LETTER_EXTS[] = {
  { "zicsr", riscv_feature::ZICSR },
  { "zifencei", riscv_feature::ZIFENCEI },
  { "zicntr", riscv_feature::ZICNTR },
  { "zihpm", riscv_feature::ZIHPM },
  { "zicbom", riscv_feature::ZICBOM },
  { "zicboz", riscv_feature::ZICBOZ },
  { "zba", riscv_feature::ZBA },
  { "zbb", riscv_feature::ZBB },
  { "zbs", riscv_feature::ZBS },
  { "svpbmt", riscv_feature::SVPBMT },
  { "svnapot", riscv_feature::SVNAPOT },
  { "svinval", riscv_feature::SVINVAL },
  { "sstc", riscv_feature::SSTC },
  { "sscofpmf", riscv_feature::SSCOFPMF },
};

constexpr char
ascii_lower (char ch) noexcept
{
  if (ch >= 'A' && ch <= 'Z')
    {
      return static_cast<char> (ch + ('a' - 'A'));
    }
  return ch;
}

constexpr bool
ascii_is_digit (char ch) noexcept
{
  return ch >= '0' && ch <= '9';
}

constexpr bool
ascii_is_alpha (char ch) noexcept
{
  const char lo = ascii_lower (ch);
  return lo >= 'a' && lo <= 'z';
}

constexpr bool
iequals (ktl::string_view a, ktl::string_view b) noexcept
{
  if (a.size () != b.size ())
    {
      return false;
    }
  for (size_t i = 0; i < a.size (); ++i)
    {
      if (ascii_lower (a[i]) != ascii_lower (b[i]))
        {
          return false;
        }
    }
  return true;
}

// Skip optional RISC-V extension version suffix: `<major>[p<minor>]`.
constexpr size_t
skip_version (ktl::string_view s, size_t pos) noexcept
{
  if (pos >= s.size () || !ascii_is_digit (s[pos]))
    {
      return pos;
    }
  while (pos < s.size () && ascii_is_digit (s[pos]))
    {
      ++pos;
    }
  if (pos + 1 < s.size () && ascii_lower (s[pos]) == 'p'
      && ascii_is_digit (s[pos + 1]))
    {
      ++pos;
      while (pos < s.size () && ascii_is_digit (s[pos]))
        {
          ++pos;
        }
    }
  return pos;
}

constexpr void
apply_single_letter (riscv_feature_set &out, char ext) noexcept
{
  switch (ascii_lower (ext))
    {
    case 'i':
      out.set (riscv_feature::I);
      break;
    case 'm':
      out.set (riscv_feature::M);
      break;
    case 'a':
      out.set (riscv_feature::A);
      break;
    case 'f':
      out.set (riscv_feature::F);
      break;
    case 'd':
      out.set (riscv_feature::D);
      break;
    case 'g':
      // G = IMAFD + Zicsr + Zifencei per RISC-V ISA specification.
      out.set (riscv_feature::I);
      out.set (riscv_feature::M);
      out.set (riscv_feature::A);
      out.set (riscv_feature::F);
      out.set (riscv_feature::D);
      out.set (riscv_feature::ZICSR);
      out.set (riscv_feature::ZIFENCEI);
      break;
    case 'c':
      out.set (riscv_feature::C);
      break;
    case 'b':
      out.set (riscv_feature::B);
      out.set (riscv_feature::ZBA);
      out.set (riscv_feature::ZBB);
      out.set (riscv_feature::ZBS);
      break;
    case 'v':
      out.set (riscv_feature::V);
      break;
    case 'h':
      out.set (riscv_feature::H);
      break;
    default:
      break;
    }
}

constexpr void
apply_multi_letter (riscv_feature_set &out, ktl::string_view token) noexcept
{
  // Strip optional trailing version (e.g., "zicbom1p0" -> "zicbom").
  size_t name_end = token.size ();
  for (size_t i = 0; i < token.size (); ++i)
    {
      if (ascii_is_digit (token[i]))
        {
          name_end = i;
          break;
        }
    }
  const ktl::string_view name = token.substr (0, name_end);
  for (const ext_entry &entry : MULTI_LETTER_EXTS)
    {
      if (iequals (name, entry.name))
        {
          out.set (entry.feature);
          return;
        }
    }
}

constinit riscv_cpu_caps g_system_caps{};
constinit bool g_system_caps_initialized = false;

} // namespace

riscv_feature_set
riscv_parse_isa_string (ktl::string_view isa) noexcept
{
  riscv_feature_set out;
  if (isa.size () < 4)
    {
      return out;
    }

  // Expect "rv64" or "rv32" prefix (case-insensitive).
  if (ascii_lower (isa[0]) != 'r' || ascii_lower (isa[1]) != 'v')
    {
      return out;
    }
  const ktl::string_view xlen = isa.substr (2, 2);
  if (xlen != "64" && xlen != "32")
    {
      return out;
    }

  size_t pos = 4;

  // Phase 1: base single-letter extensions until the first '_' or end.
  while (pos < isa.size ())
    {
      const char ch = isa[pos];
      if (ch == '_')
        {
          ++pos;
          break;
        }
      if (!ascii_is_alpha (ch))
        {
          ++pos;
          continue;
        }

      // Some ISA strings attach multi-letter z/s/x without a leading '_'.
      const char lo = ascii_lower (ch);
      if (lo == 'z' || lo == 's' || lo == 'x')
        {
          break;
        }

      apply_single_letter (out, ch);
      pos = skip_version (isa, pos + 1);
    }

  // Phase 2: underscore-separated multi-letter (or single-letter) tokens.
  while (pos < isa.size ())
    {
      while (pos < isa.size () && isa[pos] == '_')
        {
          ++pos;
        }
      if (pos >= isa.size ())
        {
          break;
        }
      const size_t next = isa.find ('_', pos);
      const size_t end = (next == ktl::string_view::npos) ? isa.size () : next;
      const ktl::string_view token = isa.substr (pos, end - pos);

      if (token.size () == 1
          || (token.size () > 1 && ascii_is_digit (token[1])))
        {
          apply_single_letter (out, token[0]);
        }
      else
        {
          apply_multi_letter (out, token);
        }

      pos = end;
    }

  return out;
}

const char *
riscv_vendor_name (uint64_t mvendorid) noexcept
{
  switch (mvendorid)
    {
    case VENDOR_SIFIVE:
      return "SiFive";
    case VENDOR_THEAD:
      return "T-Head";
    default:
      return nullptr;
    }
}

const char *
riscv_arch_name (uint64_t mvendorid, uint64_t marchid) noexcept
{
  if (mvendorid == VENDOR_SIFIVE && marchid == SIFIVE_ARCH_7SERIES)
    {
      return "7-Series Processor (E7/S7/U7)";
    }
  if (mvendorid == VENDOR_THEAD && marchid == 0)
    {
      return "9-Series Processor (C9/E9)";
    }
  return nullptr;
}

void
riscv_cpu_caps_reset () noexcept
{
  g_system_caps = riscv_cpu_caps{};
  g_system_caps_initialized = false;
}

void
riscv_cpu_caps_add_hart (const riscv_cpu_caps &hart_caps) noexcept
{
  if (!g_system_caps_initialized)
    {
      g_system_caps = hart_caps;
      g_system_caps_initialized = true;
      return;
    }

  // System-wide features are the safe intersection across all harts.
  g_system_caps.features &= hart_caps.features;

  if (!g_system_caps.features.has (riscv_feature::ZICBOM)
      || hart_caps.cbom_block_size == 0)
    {
      g_system_caps.cbom_block_size = 0;
    }
  else
    {
      g_system_caps.cbom_block_size = ktl::min (g_system_caps.cbom_block_size,
                                                hart_caps.cbom_block_size);
    }

  if (!g_system_caps.features.has (riscv_feature::ZICBOZ)
      || hart_caps.cboz_block_size == 0)
    {
      g_system_caps.cboz_block_size = 0;
    }
  else
    {
      g_system_caps.cboz_block_size = ktl::min (g_system_caps.cboz_block_size,
                                                hart_caps.cboz_block_size);
    }

  if (!g_system_caps.features.has (riscv_feature::V) || hart_caps.vlenb == 0)
    {
      g_system_caps.vlenb = 0;
    }
  else
    {
      g_system_caps.vlenb = ktl::min (g_system_caps.vlenb, hart_caps.vlenb);
    }
}

const riscv_cpu_caps &
riscv_system_caps () noexcept
{
  return g_system_caps;
}

bool
riscv_has_feature (riscv_feature feature) noexcept
{
  return g_system_caps.features.has (feature);
}
