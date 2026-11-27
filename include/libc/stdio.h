// SPDX-License-Identifier: MIT
// Copyright 2020 The Fuchsia Authors

#ifndef LIBC_STDIO_H
#define LIBC_STDIO_H

#include <libc/stdarg.h>
#include <linux/stddef.h>
#include <linux/types.h>

// All anybody really wants from stdio is printf.

#ifdef __cplusplus
#include <ktl/string_view.h>

class FILE {
 public:
  // This is basically equivalent to having a virtual Write function with
  // subclasses providing their own data members in lieu of ptr.  But it's
  // simpler and avoids a vtable that might need address fixup at load time.

  using Callback = int(void*, ktl::string_view);

  FILE() = default;

  constexpr FILE(Callback* write, void* ptr) : write_(write), ptr_(ptr) {}

  template <typename T>
  explicit FILE(T* writer)
      : write_([](void* ptr, ktl::string_view s) {
          return static_cast<T*>(ptr)->Write(s);
        }),
        ptr_(writer) {}

  // This is what fprintf calls to do output.
  int Write(ktl::string_view s) { return write_(ptr_, s); }

  constexpr explicit operator bool() const { return write_; }

  constexpr bool operator==(const FILE& other) const {
    return write_ == other.write_ && ptr_ == other.ptr_;
  }

  constexpr bool operator!=(const FILE& other) const {
    return !(*this == other);
  }

  // This is not defined by libc itself.  The kernel defines it to point at
  // the default console output mechanism.
  static FILE stdout_;

 private:
  Callback* write_ = nullptr;
  void* ptr_ = nullptr;
};

#define stdout (&FILE::stdout_)

inline int fputc(int c, FILE* f) {
  const unsigned char uc = static_cast<unsigned char>(c);
  return f->Write({reinterpret_cast<const char*>(&uc), 1}) == 1 ? uc : -1;
}

inline int putc(int c, FILE* f) { return fputc(c, f); }

inline int putchar(int c) { return fputc(c, stdout); }

inline int fputs(const char* s, FILE* f) {
  ktl::string_view str(s);
  return f->Write(str) == static_cast<int>(str.size()) ? 0 : -1;
}

inline int puts(const char* s) {
  return fputs(s, stdout) == 0 ? putchar('\n') : -1;
}

#else  // !__cplusplus

// C users just need the function declarations.
typedef struct _FILE_is_opaque FILE;

#endif  // __cplusplus

#ifdef __cplusplus
extern "C" {
#endif

int printf(const char*, ...) __attribute__((__format__(__printf__, 1, 2)));
int fprintf(FILE*, const char*, ...)
    __attribute__((__format__(__printf__, 2, 3)));
int snprintf(char* buf, size_t len, const char*, ...)
    __attribute__((__format__(__printf__, 3, 4)));

int vprintf(const char*, va_list);
int vfprintf(FILE*, const char*, va_list);
int vsnprintf(char* buf, size_t len, const char*, va_list);

#ifdef __cplusplus
}
#endif

#endif  // LIBC_STDIO_H
