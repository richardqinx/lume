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
// Freestanding C++23 <limits> subset for the Lume kernel.

#ifndef KTL_LIMITS_H
#define KTL_LIMITS_H

#include <ktl/type_traits.h>
#include <stddef.h>
#include <stdint.h>

namespace ktl
{

enum float_denorm_style
{
  denorm_indeterminate = -1,
  denorm_absent = 0,
  denorm_present = 1,
};

enum float_round_style
{
  round_indeterminate = -1,
  round_toward_zero = 0,
  round_to_nearest = 1,
  round_toward_infinity = 2,
  round_toward_neg_infinity = 3,
};

template <typename T>
struct numeric_limits
{
  static constexpr bool is_specialized = false;
  static constexpr bool is_signed = false;
  static constexpr bool is_integer = false;
  static constexpr bool is_exact = false;
  static constexpr bool is_bounded = false;
  static constexpr bool is_modulo = false;
  static constexpr int digits = 0;
  static constexpr int digits10 = 0;
  static constexpr int max_digits10 = 0;
  static constexpr int radix = 0;
  static constexpr int min_exponent = 0;
  static constexpr int min_exponent10 = 0;
  static constexpr int max_exponent = 0;
  static constexpr int max_exponent10 = 0;
  static constexpr bool has_infinity = false;
  static constexpr bool has_quiet_NaN = false;
  static constexpr bool has_signaling_NaN = false;
  static constexpr float_denorm_style has_denorm = denorm_indeterminate;
  static constexpr bool has_denorm_loss = false;
  static constexpr bool is_iec559 = false;
  static constexpr bool traps = false;
  static constexpr bool tinyness_before = false;
  static constexpr float_round_style round_style = round_indeterminate;

  static constexpr T min () noexcept { return T{}; }
  static constexpr T max () noexcept { return T{}; }
  static constexpr T lowest () noexcept { return T{}; }
  static constexpr T epsilon () noexcept { return T{}; }
  static constexpr T round_error () noexcept { return T{}; }
  static constexpr T infinity () noexcept { return T{}; }
  static constexpr T quiet_NaN () noexcept { return T{}; }
  static constexpr T signaling_NaN () noexcept { return T{}; }
  static constexpr T denorm_min () noexcept { return T{}; }
};

template <typename T>
  requires (is_integral_v<T> && !is_same_v<remove_cv_t<T>, bool>)
struct numeric_limits<T>
{
  using value_type = T;
  using unsigned_type = make_unsigned_t<T>;

  static constexpr bool is_specialized = true;
  static constexpr bool is_signed = ktl::is_signed_v<T>;
  static constexpr bool is_integer = true;
  static constexpr bool is_exact = true;
  static constexpr bool is_bounded = true;
  static constexpr bool is_modulo = !is_signed;
  static constexpr int radix = 2;
  static constexpr int digits
      = static_cast<int> (sizeof (T) * __CHAR_BIT__)
        - (is_signed ? 1 : 0);
  static constexpr int digits10 = (digits * 301) / 1000;
  static constexpr int max_digits10 = 0;
  static constexpr int min_exponent = 0;
  static constexpr int min_exponent10 = 0;
  static constexpr int max_exponent = 0;
  static constexpr int max_exponent10 = 0;
  static constexpr bool has_infinity = false;
  static constexpr bool has_quiet_NaN = false;
  static constexpr bool has_signaling_NaN = false;
  static constexpr float_denorm_style has_denorm = denorm_absent;
  static constexpr bool has_denorm_loss = false;
  static constexpr bool is_iec559 = false;
  static constexpr bool traps = false;
  static constexpr bool tinyness_before = false;
  static constexpr float_round_style round_style = round_toward_zero;

  static constexpr T max () noexcept
  {
    if constexpr (is_signed)
      return static_cast<T> (static_cast<unsigned_type> (~unsigned_type{}) >> 1);
    else
      return static_cast<T> (static_cast<unsigned_type> (~unsigned_type{}));
  }

  static constexpr T min () noexcept
  {
    if constexpr (is_signed)
      return static_cast<T> (-max () - 1);
    else
      return T{};
  }

  static constexpr T lowest () noexcept { return min (); }
  static constexpr T epsilon () noexcept { return T{}; }
  static constexpr T round_error () noexcept { return T{}; }
  static constexpr T infinity () noexcept { return T{}; }
  static constexpr T quiet_NaN () noexcept { return T{}; }
  static constexpr T signaling_NaN () noexcept { return T{}; }
  static constexpr T denorm_min () noexcept { return T{}; }
};

template <>
struct numeric_limits<bool>
{
  static constexpr bool is_specialized = true;
  static constexpr bool is_signed = false;
  static constexpr bool is_integer = true;
  static constexpr bool is_exact = true;
  static constexpr bool is_bounded = true;
  static constexpr bool is_modulo = false;
  static constexpr int radix = 2;
  static constexpr int digits = 1;
  static constexpr int digits10 = 0;
  static constexpr int max_digits10 = 0;
  static constexpr int min_exponent = 0;
  static constexpr int min_exponent10 = 0;
  static constexpr int max_exponent = 0;
  static constexpr int max_exponent10 = 0;
  static constexpr bool has_infinity = false;
  static constexpr bool has_quiet_NaN = false;
  static constexpr bool has_signaling_NaN = false;
  static constexpr float_denorm_style has_denorm = denorm_absent;
  static constexpr bool has_denorm_loss = false;
  static constexpr bool is_iec559 = false;
  static constexpr bool traps = false;
  static constexpr bool tinyness_before = false;
  static constexpr float_round_style round_style = round_toward_zero;

  static constexpr bool min () noexcept { return false; }
  static constexpr bool max () noexcept { return true; }
  static constexpr bool lowest () noexcept { return false; }
  static constexpr bool epsilon () noexcept { return false; }
  static constexpr bool round_error () noexcept { return false; }
  static constexpr bool infinity () noexcept { return false; }
  static constexpr bool quiet_NaN () noexcept { return false; }
  static constexpr bool signaling_NaN () noexcept { return false; }
  static constexpr bool denorm_min () noexcept { return false; }
};

#if defined(__FLT_IS_IEC_60559__)
#define KTL_FLOAT_IS_IEC559 (__FLT_IS_IEC_60559__ != 0)
#elif defined(__STDC_IEC_559__)
#define KTL_FLOAT_IS_IEC559 (__STDC_IEC_559__ != 0)
#else
#define KTL_FLOAT_IS_IEC559 false
#endif

#define KTL_FLOAT_LIMITS_CONST(Prefix, Name) Prefix##Name##__

#define KTL_DEFINE_FLOAT_NUMERIC_LIMITS(Type, Prefix, BuiltinSuffix) \
  template <> \
  struct numeric_limits<Type> \
  { \
    static constexpr bool is_specialized = true; \
    static constexpr bool is_signed = true; \
    static constexpr bool is_integer = false; \
    static constexpr bool is_exact = false; \
    static constexpr bool is_bounded = true; \
    static constexpr bool is_modulo = false; \
    static constexpr int radix = 2; \
    static constexpr int digits = KTL_FLOAT_LIMITS_CONST(Prefix, MANT_DIG); \
    static constexpr int digits10 = KTL_FLOAT_LIMITS_CONST(Prefix, DIG); \
    static constexpr int max_digits10 = KTL_FLOAT_LIMITS_CONST(Prefix, DECIMAL_DIG); \
    static constexpr int min_exponent = KTL_FLOAT_LIMITS_CONST(Prefix, MIN_EXP); \
    static constexpr int min_exponent10 = KTL_FLOAT_LIMITS_CONST(Prefix, MIN_10_EXP); \
    static constexpr int max_exponent = KTL_FLOAT_LIMITS_CONST(Prefix, MAX_EXP); \
    static constexpr int max_exponent10 = KTL_FLOAT_LIMITS_CONST(Prefix, MAX_10_EXP); \
    static constexpr bool has_infinity = KTL_FLOAT_LIMITS_CONST(Prefix, HAS_INFINITY); \
    static constexpr bool has_quiet_NaN = KTL_FLOAT_LIMITS_CONST(Prefix, HAS_QUIET_NAN); \
    static constexpr bool has_signaling_NaN \
        = KTL_FLOAT_IS_IEC559 && KTL_FLOAT_LIMITS_CONST(Prefix, HAS_QUIET_NAN); \
    static constexpr float_denorm_style has_denorm \
        = KTL_FLOAT_LIMITS_CONST(Prefix, HAS_DENORM) ? denorm_present : denorm_absent; \
    static constexpr bool has_denorm_loss = false; \
    static constexpr bool is_iec559 = KTL_FLOAT_IS_IEC559; \
    static constexpr bool traps = false; \
    static constexpr bool tinyness_before = false; \
    static constexpr float_round_style round_style = round_to_nearest; \
    static constexpr Type min () noexcept { return KTL_FLOAT_LIMITS_CONST(Prefix, MIN); } \
    static constexpr Type max () noexcept { return KTL_FLOAT_LIMITS_CONST(Prefix, MAX); } \
    static constexpr Type lowest () noexcept { return -max (); } \
    static constexpr Type epsilon () noexcept { return KTL_FLOAT_LIMITS_CONST(Prefix, EPSILON); } \
    static constexpr Type round_error () noexcept { return static_cast<Type> (0.5); } \
    static constexpr Type infinity () noexcept \
    { return __builtin_inf##BuiltinSuffix (); } \
    static constexpr Type quiet_NaN () noexcept \
    { return __builtin_nan##BuiltinSuffix (""); } \
    static constexpr Type signaling_NaN () noexcept \
    { return __builtin_nans##BuiltinSuffix (""); } \
    static constexpr Type denorm_min () noexcept { return KTL_FLOAT_LIMITS_CONST(Prefix, DENORM_MIN); } \
  };

KTL_DEFINE_FLOAT_NUMERIC_LIMITS (float, __FLT_, f)
KTL_DEFINE_FLOAT_NUMERIC_LIMITS (double, __DBL_, )
KTL_DEFINE_FLOAT_NUMERIC_LIMITS (long double, __LDBL_, l)

#undef KTL_DEFINE_FLOAT_NUMERIC_LIMITS
#undef KTL_FLOAT_LIMITS_CONST
#undef KTL_FLOAT_IS_IEC559

} // namespace ktl

#endif // KTL_LIMITS_H
