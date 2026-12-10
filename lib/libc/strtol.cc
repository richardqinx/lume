/*  $OpenBSD: strtol.c,v 1.7 2005/08/08 08:05:37 espie Exp $ */
/*-
 * Copyright (c) 1990 The Regents of the University of California.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <libc/ctype.h>
#include <libc/limits.h>
#include <libc/stdlib.h>

/*
 * Convert a string to a long integer.
 *
 * Ignores `locale' stuff.  Assumes that the upper and lower case
 * alphabets and digits are each contiguous.
 */
long
strtol (const char *nptr, char **endptr, int base)
{
  const char *s = nptr;
  long acc = 0;
  long cutoff = 0;
  int c = 0;
  int neg = 0;
  int any = 0;
  int cutlim = 0;

  /*
   * Skip white space and pick up leading +/- sign if any.
   * If base is 0, allow 0x for hex and 0 for octal, else
   * assume decimal; if base is already 16, allow 0x.
   */
  do
    {
      c = static_cast<unsigned char> (*s++);
    }
  while (isspace (c));

  if (c == '-')
    {
      neg = 1;
      c = static_cast<unsigned char> (*s++);
    }
  else
    {
      neg = 0;
      if (c == '+')
        {
          c = static_cast<unsigned char> (*s++);
        }
    }

  if ((base == 0 || base == 16) && c == '0' && (*s == 'x' || *s == 'X'))
    {
      c = static_cast<unsigned char> (s[1]);
      s += 2;
      base = 16;
    }
  if (base == 0)
    {
      base = (c == '0') ? 8 : 10;
    }

  /*
   * Compute the cutoff between legal and overflowing values: the largest
   * legal magnitude divided by the base. Above cutoff, another digit must
   * overflow; at cutoff, cutlim decides whether the last digit is legal.
   * For 32-bit long and base 10, cutoff is 214748364 and cutlim is 7 for
   * positive values or 8 for negative values. The negative accumulation
   * below represents LONG_MIN without first forming its positive magnitude.
   *
   * Set `any` if any digits were consumed; make it negative on overflow.
   * Continue consuming digits after overflow, then return the saturated
   * endpoint. Lume's freestanding version does not set errno.
   */
  cutoff = neg ? LONG_MIN : LONG_MAX;
  cutlim = static_cast<int> (cutoff % base);
  cutoff /= base;
  if (neg)
    {
      if (cutlim > 0)
        {
          cutlim -= base;
          cutoff += 1;
        }
      cutlim = -cutlim;
    }

  for (acc = 0, any = 0;; c = static_cast<unsigned char> (*s++))
    {
      if (isdigit (c))
        {
          c -= '0';
        }
      else if (isalpha (c))
        {
          c -= isupper (c) ? 'A' - 10 : 'a' - 10;
        }
      else
        {
          break;
        }
      if (c >= base)
        {
          break;
        }
      if (any < 0)
        {
          continue;
        }
      if (neg)
        {
          if (acc < cutoff || (acc == cutoff && c > cutlim))
            {
              any = -1;
              acc = LONG_MIN;
            }
          else
            {
              any = 1;
              acc *= base;
              acc -= c;
            }
        }
      else
        {
          if (acc > cutoff || (acc == cutoff && c > cutlim))
            {
              any = -1;
              acc = LONG_MAX;
            }
          else
            {
              any = 1;
              acc *= base;
              acc += c;
            }
        }
    }

  if (endptr != nullptr)
    {
      *endptr = const_cast<char *> (any ? s - 1 : nptr);
    }
  return acc;
}
