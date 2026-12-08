// SPDX-License-Identifier: MIT
// Copyright 2016 The Fuchsia Authors
// Copyright (c) 2008-2014 Travis Geiselbrecht
//
// Use of this source code is governed by a MIT-style
// license that can be found in the LICENSE file or at
// https://opensource.org/licenses/MIT

#include <ktl/algorithm.h>
#include <ktl/string_view.h>
#include <libc/stdarg.h>
#include <libc/stdint.h>
#include <libc/stdio.h>
#include <libc/string.h>
#include <lume/compiler.h>

namespace
{

constexpr unsigned int LONGFLAG = 0x00000001u;
constexpr unsigned int LONGLONGFLAG = 0x00000002u;
constexpr unsigned int HALFFLAG = 0x00000004u;
constexpr unsigned int HALFHALFFLAG = 0x00000008u;
constexpr unsigned int SIZETFLAG = 0x00000010u;
constexpr unsigned int INTMAXFLAG = 0x00000020u;
constexpr unsigned int PTRDIFFFLAG = 0x00000040u;
constexpr unsigned int ALTFLAG = 0x00000080u;
constexpr unsigned int CAPSFLAG = 0x00000100u;
constexpr unsigned int SHOWSIGNFLAG = 0x00000200u;
constexpr unsigned int SIGNEDFLAG = 0x00000400u;
constexpr unsigned int LEFTFORMATFLAG = 0x00000800u;
constexpr unsigned int LEADZEROFLAG = 0x00001000u;
constexpr unsigned int BLANKPOSFLAG = 0x00002000u;
constexpr unsigned int FIELDWIDTHFLAG = 0x00004000u;
constexpr unsigned int FIELDPRECISIONFLAG = 0x00008000u;

constexpr char HEXTABLE[] = { '0', '1', '2', '3', '4', '5', '6', '7',
                              '8', '9', 'a', 'b', 'c', 'd', 'e', 'f' };
constexpr char HEXTABLE_CAPS[] = { '0', '1', '2', '3', '4', '5', '6', '7',
                                   '8', '9', 'A', 'B', 'C', 'D', 'E', 'F' };

LX_NO_INLINE char *
longlong_to_string (char *buf, unsigned long long n, size_t len,
                    unsigned int flag, char *signchar)
{
  size_t pos = len;
  bool negative = false;

  if ((flag & SIGNEDFLAG) != 0 && static_cast<long long> (n) < 0)
    {
      negative = true;
      n = -n;
    }

  buf[--pos] = 0;

  // Only do the math if the number is >= 10.
  while (n >= 10)
    {
      int digit = static_cast<int> (n % 10);
      n /= 10;
      buf[--pos] = static_cast<char> (digit + '0');
    }
  buf[--pos] = static_cast<char> (n + '0');

  if (negative)
    {
      *signchar = '-';
    }
  else if ((flag & SHOWSIGNFLAG) != 0)
    {
      *signchar = '+';
    }
  else if ((flag & BLANKPOSFLAG) != 0)
    {
      *signchar = ' ';
    }
  else
    {
      *signchar = '\0';
    }

  return &buf[pos];
}

LX_NO_INLINE const char *
longlong_to_hexstring (char *buf, unsigned long long u, size_t len,
                       unsigned int flag)
{
  size_t pos = len;
  const char *table = ((flag & CAPSFLAG) != 0) ? HEXTABLE_CAPS : HEXTABLE;

  // Special case because ALTFLAG does not prepend 0x to 0.
  if (u == 0)
    {
      return "0";
    }

  buf[--pos] = 0;

  do
    {
      unsigned int digit = static_cast<unsigned int> (u % 16);
      u /= 16;
      buf[--pos] = table[digit];
    }
  while (u != 0);

  // ALTFLAG processing with LEADZEROFLAG is done later when outputting, since
  // 0x needs to be prepended to the zero pad.
  if ((flag & (ALTFLAG | LEADZEROFLAG)) == ALTFLAG)
    {
      buf[--pos] = ((flag & CAPSFLAG) != 0) ? 'X' : 'x';
      buf[--pos] = '0';
    }

  return &buf[pos];
}

} // namespace

int
vfprintf (FILE *out, const char *fmt, va_list ap)
{
  int err = 0;
  char c = '\0';
  unsigned char uc = 0;
  const char *s = nullptr;
  size_t string_len = 0;
  unsigned long long n = 0;
  void *ptr = nullptr;
  unsigned int flags = 0;
  unsigned int *format_num = nullptr;
  unsigned int width = 0;
  unsigned int precision = 0;
  char signchar = '\0';
  size_t chars_written = 0;
  char num_buffer[32];

#define OUTPUT_STRING(str, len)                                               \
  do                                                                          \
    {                                                                         \
      err = out->write ({ (str), (len) });                                    \
      if (err < 0)                                                            \
        {                                                                     \
          goto exit;                                                          \
        }                                                                     \
      else                                                                    \
        {                                                                     \
          chars_written += static_cast<size_t> (err);                         \
        }                                                                     \
    }                                                                         \
  while (0)

#define OUTPUT_CHAR(ch)                                                       \
  do                                                                          \
    {                                                                         \
      char temp_ch[1] = { static_cast<char> (ch) };                           \
      OUTPUT_STRING (temp_ch, 1);                                             \
    }                                                                         \
  while (0)

  for (;;)
    {
      flags = 0;
      format_num = nullptr;
      width = 0;
      precision = 0;
      signchar = '\0';

      // Handle regular chars that aren't format related.
      s = fmt;
      string_len = 0;
      while ((c = *fmt++) != 0)
        {
          if (c == '%')
            {
              break;
            }
          string_len++;
        }

      OUTPUT_STRING (s, string_len);

      if (c == 0)
        {
          break;
        }

    next_format:
      c = *fmt++;
      if (c == 0)
        {
          break;
        }

      switch (c)
        {
        case '0' ... '9':
          if ((flags & FIELDPRECISIONFLAG) == 0)
            {
              flags |= FIELDWIDTHFLAG;
              format_num = &width;
            }
          if (c == '0' && *format_num == 0)
            {
              flags |= LEADZEROFLAG;
            }
          *format_num *= 10;
          *format_num += static_cast<unsigned int> (c - '0');
          goto next_format;
        case '*':
          {
            flags |= FIELDWIDTHFLAG;
            format_num = &width;
            int signed_width = va_arg (ap, int);
            if (signed_width < 0)
              {
                flags |= LEFTFORMATFLAG;
                signed_width = -signed_width;
              }
            width = static_cast<unsigned int> (signed_width);
            goto next_format;
          }
        case '.':
          c = *fmt;
          flags |= FIELDPRECISIONFLAG;
          format_num = &precision;
          if (c == '*')
            {
              fmt++;
              precision = static_cast<unsigned int> (va_arg (ap, int));
            }
          else if (c == 's')
            {
              // %.s is invalid; match glibc behavior by producing no output.
              fmt++;
            }
          goto next_format;
        case '%':
          OUTPUT_CHAR ('%');
          break;
        case 'c':
          uc = static_cast<unsigned char> (va_arg (ap, unsigned int));
          OUTPUT_CHAR (uc);
          break;
        case 's':
          s = va_arg (ap, const char *);
          if (s == nullptr)
            {
              s = "<null>";
            }
          flags &= ~LEADZEROFLAG;
          goto output_string;
        case 'V':
          {
            // string_view is "POD enough".
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnon-pod-varargs"
#endif
            ktl::string_view sv = va_arg (ap, ktl::string_view);
#ifdef __clang__
#pragma clang diagnostic pop
#endif
            s = sv.data ();
            string_len = sv.size ();
            if ((flags & FIELDPRECISIONFLAG) != 0)
              {
                string_len
                    = ktl::min (string_len, static_cast<size_t> (precision));
              }
            flags &= ~LEADZEROFLAG;
            goto output_string_with_len;
          }
        case '-':
          flags |= LEFTFORMATFLAG;
          goto next_format;
        case '+':
          flags |= SHOWSIGNFLAG;
          goto next_format;
        case ' ':
          flags |= BLANKPOSFLAG;
          goto next_format;
        case '#':
          flags |= ALTFLAG;
          goto next_format;
        case 'l':
          if ((flags & LONGFLAG) != 0)
            {
              flags |= LONGLONGFLAG;
            }
          flags |= LONGFLAG;
          goto next_format;
        case 'h':
          if ((flags & HALFFLAG) != 0)
            {
              flags |= HALFHALFFLAG;
            }
          flags |= HALFFLAG;
          goto next_format;
        case 'z':
          flags |= SIZETFLAG;
          goto next_format;
        case 'j':
          flags |= INTMAXFLAG;
          goto next_format;
        case 't':
          flags |= PTRDIFFFLAG;
          goto next_format;
        case 'i':
        case 'd':
          n = ((flags & LONGLONGFLAG) != 0)
                  ? static_cast<unsigned long long> (va_arg (ap, long long))
              : ((flags & LONGFLAG) != 0)
                  ? static_cast<unsigned long long> (va_arg (ap, long))
              : ((flags & HALFHALFFLAG) != 0)
                  ? static_cast<unsigned long long> (
                        static_cast<signed char> (va_arg (ap, int)))
              : ((flags & HALFFLAG) != 0)
                  ? static_cast<unsigned long long> (
                        static_cast<short> (va_arg (ap, int)))
              : ((flags & SIZETFLAG) != 0)
                  ? static_cast<unsigned long long> (va_arg (ap, intptr_t))
              : ((flags & INTMAXFLAG) != 0)
                  ? static_cast<unsigned long long> (va_arg (ap, intmax_t))
              : ((flags & PTRDIFFFLAG) != 0)
                  ? static_cast<unsigned long long> (va_arg (ap, ptrdiff_t))
                  : static_cast<unsigned long long> (
                        static_cast<long long> (va_arg (ap, int)));
          flags |= SIGNEDFLAG;
          s = longlong_to_string (num_buffer, n, sizeof (num_buffer), flags,
                                  &signchar);
          goto output_string;
        case 'u':
          n = ((flags & LONGLONGFLAG) != 0) ? va_arg (ap, unsigned long long)
              : ((flags & LONGFLAG) != 0)   ? va_arg (ap, unsigned long)
              : ((flags & HALFHALFFLAG) != 0)
                  ? static_cast<unsigned char> (va_arg (ap, unsigned int))
              : ((flags & HALFFLAG) != 0)
                  ? static_cast<unsigned short> (va_arg (ap, unsigned int))
              : ((flags & SIZETFLAG) != 0)  ? va_arg (ap, size_t)
              : ((flags & INTMAXFLAG) != 0) ? va_arg (ap, uintmax_t)
              : ((flags & PTRDIFFFLAG) != 0)
                  ? static_cast<uintptr_t> (va_arg (ap, ptrdiff_t))
                  : va_arg (ap, unsigned int);
          s = longlong_to_string (num_buffer, n, sizeof (num_buffer), flags,
                                  &signchar);
          goto output_string;
        case 'p':
          flags |= SIZETFLAG | ALTFLAG;
          goto hex;
        case 'X':
          flags |= CAPSFLAG;
          [[fallthrough]];
        case 'x':
        hex:
          n = ((flags & LONGLONGFLAG) != 0) ? va_arg (ap, unsigned long long)
              : ((flags & LONGFLAG) != 0)   ? va_arg (ap, unsigned long)
              : ((flags & HALFHALFFLAG) != 0)
                  ? static_cast<unsigned char> (va_arg (ap, unsigned int))
              : ((flags & HALFFLAG) != 0)
                  ? static_cast<unsigned short> (va_arg (ap, unsigned int))
              : ((flags & SIZETFLAG) != 0)  ? va_arg (ap, size_t)
              : ((flags & INTMAXFLAG) != 0) ? va_arg (ap, uintmax_t)
              : ((flags & PTRDIFFFLAG) != 0)
                  ? static_cast<uintptr_t> (va_arg (ap, ptrdiff_t))
                  : va_arg (ap, unsigned int);
          s = longlong_to_hexstring (num_buffer, n, sizeof (num_buffer),
                                     flags);

          // Normalize c so output_string knows this is printing hex.
          c = 'x';

          if (n == 0 || (flags & LEADZEROFLAG) == 0)
            {
              flags &= ~ALTFLAG;
            }
          goto output_string;
        case 'n':
          ptr = va_arg (ap, void *);
          if ((flags & LONGLONGFLAG) != 0)
            {
              *static_cast<long long *> (ptr)
                  = static_cast<long long> (chars_written);
            }
          else if ((flags & LONGFLAG) != 0)
            {
              *static_cast<long *> (ptr) = static_cast<long> (chars_written);
            }
          else if ((flags & HALFHALFFLAG) != 0)
            {
              *static_cast<signed char *> (ptr)
                  = static_cast<signed char> (chars_written);
            }
          else if ((flags & HALFFLAG) != 0)
            {
              *static_cast<short *> (ptr) = static_cast<short> (chars_written);
            }
          else if ((flags & SIZETFLAG) != 0)
            {
              *static_cast<size_t *> (ptr) = chars_written;
            }
          else
            {
              *static_cast<int *> (ptr) = static_cast<int> (chars_written);
            }
          break;
        default:
          OUTPUT_CHAR ('%');
          OUTPUT_CHAR (c);
          break;
        }

      continue;

    output_string:
      if ((flags & FIELDPRECISIONFLAG) != 0)
        {
          // Don't look past the specified length; string may be unterminated.
          string_len = strnlen (s, static_cast<size_t> (precision));
        }
      else
        {
          string_len = strlen (s);
        }
    output_string_with_len:

      if ((flags & LEFTFORMATFLAG) != 0)
        {
          OUTPUT_STRING (s, string_len);
          unsigned int written = static_cast<unsigned int> (err);

          for (; width > written; width--)
            {
              OUTPUT_CHAR (' ');
            }
        }
      else
        {
          if (signchar != '\0' && width > 0)
            {
              width--;
            }

          if ((flags & LEADZEROFLAG) != 0 && signchar != '\0')
            {
              OUTPUT_CHAR (signchar);
            }

          if (c == 'x' && (flags & ALTFLAG) != 0)
            {
              OUTPUT_CHAR ('0');
              OUTPUT_CHAR (((flags & CAPSFLAG) != 0) ? 'X' : 'x');
              if (width >= 2)
                {
                  width -= 2;
                }
            }

          for (; width > string_len; width--)
            {
              OUTPUT_CHAR (((flags & LEADZEROFLAG) != 0) ? '0' : ' ');
            }

          if ((flags & LEADZEROFLAG) == 0 && signchar != '\0')
            {
              OUTPUT_CHAR (signchar);
            }

          OUTPUT_STRING (s, string_len);
        }
      continue;
    }

#undef OUTPUT_STRING
#undef OUTPUT_CHAR

exit:
  return (err < 0) ? err : static_cast<int> (chars_written);
}

int
fprintf (FILE *f, const char *fmt, ...)
{
  va_list args;
  va_start (args, fmt);
  int result = vfprintf (f, fmt, args);
  va_end (args);
  return result;
}
