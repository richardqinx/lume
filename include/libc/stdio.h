// SPDX-License-Identifier: MIT
// Copyright 2020 The Fuchsia Authors

#ifndef LIBC_STDIO_H
#define LIBC_STDIO_H

#include <stddef.h>
#include <stdint.h>

#include <libc/stdarg.h>
#include <lume/compiler.h>

// All anybody really wants from stdio is printf.

#ifdef __cplusplus
#include <ktl/string_view.h>

class FILE
{
public:
  // This is basically equivalent to having a virtual write function with
  // subclasses providing their own data members in lieu of ptr. But it's
  // simpler and avoids a vtable that might need address fixup at load time. It
  // also avoids the double indirection of a one-entry virtual table, at the
  // cost of accessing writer data indirectly through the callback's ptr.

  using callback = int (void *, ktl::string_view);

  FILE () = default;

  constexpr FILE (callback *write_fn, void *ptr) noexcept
      : m_write (write_fn), m_ptr (ptr)
  {
  }

  template <typename T>
  explicit FILE (T *writer) noexcept
      : m_write ([] (void *ptr, ktl::string_view s)
                   { return static_cast<T *> (ptr)->write (s); }),
        m_ptr (writer)
  {
  }

  // This is what fprintf calls to do output.
  int
  write (ktl::string_view s)
  {
    return m_write (m_ptr, s);
  }

  constexpr explicit
  operator bool () const noexcept
  {
    return m_write != nullptr;
  }

  constexpr bool
  operator== (const FILE &other) const noexcept
  {
    return m_write == other.m_write && m_ptr == other.m_ptr;
  }

  constexpr bool
  operator!= (const FILE &other) const noexcept
  {
    return !(*this == other);
  }

  // This is not defined by libc itself. The kernel defines it to point at the
  // default console output mechanism.
  static FILE stdout_file;

private:
  callback *m_write = nullptr;
  void *m_ptr = nullptr;
};

#define stdout (&FILE::stdout_file)

inline int
fputc (int c, FILE *f)
{
  const unsigned char uc = static_cast<unsigned char> (c);
  return f->write ({ reinterpret_cast<const char *> (&uc), 1 }) == 1 ? uc : -1;
}

inline int
putc (int c, FILE *f)
{
  return fputc (c, f);
}

inline int
putchar (int c)
{
  return fputc (c, stdout);
}

inline int
fputs (const char *s, FILE *f)
{
  ktl::string_view str (s);
  return f->write (str) == static_cast<int> (str.size ()) ? 0 : -1;
}

inline int
puts (const char *s)
{
  return fputs (s, stdout) == 0 ? putchar ('\n') : -1;
}

#else // !__cplusplus

// C users just need the function declarations.
typedef struct _FILE_is_opaque FILE;

#endif // __cplusplus

LX_BEGIN_CDECLS

int printf (const char *, ...) LX_PRINTF_FORMAT (1, 2);
int fprintf (FILE *, const char *, ...) LX_PRINTF_FORMAT (2, 3);
int snprintf (char *buf, size_t len, const char *, ...)
    LX_PRINTF_FORMAT (3, 4);

int vprintf (const char *, va_list);
int vfprintf (FILE *, const char *, va_list);
int vsnprintf (char *buf, size_t len, const char *, va_list);

LX_END_CDECLS

#endif // LIBC_STDIO_H
