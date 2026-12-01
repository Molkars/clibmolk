#ifndef MOLKIE_CSTR_H
#define MOLKIE_CSTR_H

#include "attr.h"
#include "err.h"
#include "io.h"
#include <stddef.h>

/// returns 0 if s is null/empty or any character in `s` is not a digit
int cstr_isdigits(const char *s);

/// parses the decimal number in `src` to `dst`. `src` must be digits only
/// (no sign, no spaces, no trailing text). `dst` is untouched on error.
/// returns an error if `src` isn't a number or doesn't fit
NODISCARD Error cstr_to_sizet(const char *src, size_t *dst);

/// [cstr_to_sizet] in base `radix` (2 to 36, else `EINVAL`). Digits past 9 are
/// letters, either case. No `0x`-style prefix: `"ff"` is 255 in radix 16 and
/// `"0xff"` is not a number
NODISCARD Error cstr_to_sizet_ex(const char *src, size_t *dst, int radix);

/// Parses all of [src] into `*dst`: decimal only, no whitespace, no trailing
/// text. `dst` is untouched on error. `EINVAL` if [src] (or [dst]) is null or
/// isn't a number, `ERANGE` if it doesn't fit.
/// - integers: optional `-`/`+` sign for the signed types, none for unsigned
/// - floats: `[+-]digits[.digits][e[+-]digits]`, also `inf`/`nan`; no hex.
///   Overflow is `ERANGE`, underflow just rounds toward zero
/// - bool: exactly `true` or `false`
///
/// `cstr_to_<name>(const char *, T *)` for each (T, name) in CSTR_TO_TYPES, or
/// let the destination pick: `cstr_to(src, &n)` (see below)
#define CSTR_TO_TYPES(X)                                                       \
  CSTR_TO_INT_TYPES(X)                                                         \
  X(float, float)                                                              \
  X(double, double)                                                            \
  X(_Bool, bool)

/// The integer subset of CSTR_TO_TYPES: these also get `_ex` (radix) parsers,
/// `cstr_to_<name>_ex(const char *, T *, int radix)`. `radix` is 2 to 36
/// (else `EINVAL`); digits past 9 are letters, either case; no `0x` prefix.
/// Same sign, `EINVAL`, `ERANGE` and untouched-`dst` rules as `cstr_to_*`.
/// `zstr_to_<name>_ex` and `String_to_<name>_ex` exist too
#define CSTR_TO_INT_TYPES(X)                                                   \
  X(short, short)                                                              \
  X(unsigned short, ushort)                                                    \
  X(int, int)                                                                  \
  X(unsigned, uint)                                                            \
  X(long, long)                                                                \
  X(unsigned long, ulong)                                                      \
  X(long long, llong)                                                          \
  X(unsigned long long, ullong)

#define CSTR_DECLARE_TO_(T, N) Error cstr_to_##N(const char *src, T *dst);
CSTR_TO_TYPES(CSTR_DECLARE_TO_)
#undef CSTR_DECLARE_TO_

#define CSTR_DECLARE_TO_EX_(T, N)                                              \
  Error cstr_to_##N##_ex(const char *src, T *dst, int radix);
CSTR_TO_INT_TYPES(CSTR_DECLARE_TO_EX_)
#undef CSTR_DECLARE_TO_EX_

#define CSTR_TO_ASSOC_(T, N) T *: cstr_to_##N,
/// `cstr_to(src, &dst)`: picks the parser from the type of `dst` at compile
/// time (C11 `_Generic`). `size_t *` works, it is one of the unsigned types.
/// Other destination types are a compile error
#define cstr_to(src, dst)                                                      \
  _Generic((dst), CSTR_TO_TYPES(CSTR_TO_ASSOC_) struct cstr_no_parse_ *:       \
               cstr_to_int)((src), (dst))

/// sets [out] to a malloc'd printf-style (`%`) formatted string based on [fmt]
/// and [...]. [out] is NULL on error. For `{}` see [cstr_format]
NODISCARD Error cstr_printf(char **out, const char *fmt, ...) PRINTF_LIKE(2, 3);

/// like `snprintf` into [s] (capacity [n]), but returns an error if the output
/// doesn't fit or can't be formatted. [s] is always NUL-terminated when
/// `n > 0`
NODISCARD Error cstr_sprintf(char *s, size_t n, const char *fmt, ...) PRINTF_LIKE(3, 4);

/// [cstr_printf] with `{}` placeholders (see io.h): `cstr_format(&s, "{}-{:>3}",
/// name, n)`. [out] is a malloc'd string you free, NULL on error. A formatted
/// NUL byte (say from a `String`) is `EINVAL`: it can't be a C string
#define cstr_format(out, ...) cstr_format_((out), io_format_args(__VA_ARGS__))
NODISCARD Error cstr_format_(char **out, const char *fmt, const FormatArg *args,
                             size_t nargs);

/// [cstr_sprintf] with `{}` placeholders: `ENOSPC` if the output doesn't fit
/// (what fits is kept, [s] stays NUL-terminated when `n > 0`)
#define cstr_sformat(s, n, ...)                                                \
  cstr_sformat_((s), (n), io_format_args(__VA_ARGS__))
NODISCARD Error cstr_sformat_(char *s, size_t n, const char *fmt,
                              const FormatArg *args, size_t nargs);

/// The `{:?}` debug form of the `n` bytes at `src`: in double quotes, with
/// escapes \0 \n \r \t \\ \" and \xNN (lowercase hex) for other bytes below
/// 0x20, 0x7f, and bytes that aren't part of valid UTF-8; valid UTF-8 passes
/// through. NULs are part of the string. Width, fill and align (default `<`)
/// apply to the whole output and count characters (quotes and each escape
/// included, a UTF-8 sequence as one). `.N` shows at most the first N source
/// bytes (never splitting a UTF-8 sequence) and writes `...` after the closing
/// quote if anything was cut. `spec.type` isn't checked
NODISCARD Error cstr_debug(Writer w, const char *src, size_t n, FormatSpec spec);

/// A counted string: `len` bytes at `p`. Not owned, not required to be
/// NUL-terminated, and may hold NULs.
typedef struct {
  int len;
  char *p;
} zstr;

// `{}` formatting: pass a zstr by address, `io_fprint(w, "{:>8}", &z)`. Same
// specs as a `char *` (width, fill, align, `.N` to truncate), but exactly `len`
// bytes are the string: it doesn't stop at a NUL, and `p[len]` is never read.
// A NULL `p` or `len <= 0` prints as empty. Don't also list zstr in
// IO_FORMAT_TYPES. `{:?}` is the debug form, same as for a String (see str.h
// and cstr_debug): quoted and escaped, so NULs and control bytes show. Any
// other type char than none, `s` or `?` is EINVAL.
#undef IO_FORMAT_EXT_CSTR
#define IO_FORMAT_EXT_CSTR(X) X(zstr)
IO_FORMAT_DEFINE(zstr)

/// 1 if `z` is one or more ASCII digits (`len` bytes, no NUL needed), else 0
int zstr_isdigits(zstr z);

/// `strcmp` for counted strings: <0, 0 or >0 as `a` sorts before, equal to or
/// after `b`. Compares `len` bytes as unsigned chars, so NULs are ordinary
/// data, and a proper prefix sorts first. A NULL `p` or `len <= 0` is empty
int zstrcmp(zstr a, zstr b);

/// Like `zstrcmp`, against the NUL-terminated `s` (NULL is empty). A NUL inside
/// `z` is data, so it sorts after the end of `s`: {3, "a\0b"} > "a"
int zcstrcmp(zstr z, const char *s);

/// Like `cstr_to_*`, for a counted string: all `z.len` bytes are the number, so
/// `p` needn't be NUL-terminated, and a NUL inside is not a number (`EINVAL`,
/// it is not cut short). A NULL `p` or `len <= 0` is `EINVAL` too. Same syntax,
/// `ERANGE` and untouched-`dst`-on-error rules as `cstr_to_*`. `ENOMEM` if a
/// long `z` needs a copy that can't be allocated
NODISCARD Error zstr_to_sizet(zstr z, size_t *dst);

/// [zstr_to_sizet] in base `radix`, see [cstr_to_sizet_ex]
NODISCARD Error zstr_to_sizet_ex(zstr z, size_t *dst, int radix);

/// `zstr_to_<name>(zstr, T *)` for each (T, name) in CSTR_TO_TYPES, or let the
/// destination pick: `zstr_to(z, &n)`
#define ZSTR_DECLARE_TO_(T, N) Error zstr_to_##N(zstr z, T *dst);
CSTR_TO_TYPES(ZSTR_DECLARE_TO_)
#undef ZSTR_DECLARE_TO_

#define ZSTR_DECLARE_TO_EX_(T, N)                                              \
  Error zstr_to_##N##_ex(zstr z, T *dst, int radix);
CSTR_TO_INT_TYPES(ZSTR_DECLARE_TO_EX_)
#undef ZSTR_DECLARE_TO_EX_

#define ZSTR_TO_ASSOC_(T, N) T *: zstr_to_##N,
#define zstr_to(z, dst)                                                        \
  _Generic((dst), CSTR_TO_TYPES(ZSTR_TO_ASSOC_) struct zstr_no_parse_ *:       \
               zstr_to_int)((z), (dst))

/// Tokenizing: split the next token off the front of `*s`. `tok` gets the bytes
/// before the first delimiter and `*s` is advanced past that delimiter, so
/// calling again gives the next token. Nothing is copied; `tok` points into the
/// original buffer. If there is no delimiter the rest of `*s` is the last
/// token and `*s` becomes empty. `ENOENT` (and `tok` empty, `*s` unchanged)
/// once `*s` is empty or NULL, which ends a loop; so "a;b" is two tokens, "a;;b"
/// is three (the middle one empty), and "a;" is one (no trailing empty token).
/// `tok` may be `s` itself. Both arguments must be non-NULL (`EINVAL`)
/// ```
/// zstr s = {11, "123;456;789"}, t;
/// while (zstrchr(&s, ';', &t).ok)
///   etry(zstr_to_int(t, &v));
/// ```
NODISCARD Error zstrchr(zstr *s, int c, zstr *tok);

/// Like `zstrchr`, but the delimiter is the NUL-terminated string `delim`
/// (`EINVAL` if it is NULL or empty)
NODISCARD Error zstrstr(zstr *s, const char *delim, zstr *tok);

/// `strtok` for a `zstr`, without the hidden state or the writes: any byte of
/// the NUL-terminated set `delims` separates tokens, and runs of delimiters
/// (and leading or trailing ones) are skipped, so tokens are never empty:
/// "  a, b;;c " with " ,;" is "a", "b", "c". `*s` is advanced past the token
/// and one delimiter. `ENOENT` (`tok` empty) when only delimiters, or nothing,
/// are left; `*s` is then advanced to the end. No static or global state: the
/// position is only `*s`. If `tok` is `s`, `s` wins (it holds the rest). `EINVAL` for
/// a NULL argument. An empty `delims` makes the whole of `*s` one token. A NUL
/// byte in `s` is an ordinary byte, never a delimiter
/// ```
/// while (zstrtok(&s, " \t,", &t).ok)
///   ...
/// ```
NODISCARD Error zstrtok(zstr *s, const char *delims, zstr *tok);

#endif // MOLKIE_CSTR_H

#if defined(MOLKIE_CSTR_IMPL) && !defined(MOLKIE_CSTR_IMPL_DONE)
#define MOLKIE_CSTR_IMPL_DONE
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int cstr_isdigits(const char *s) {
  if (!s || !*s)
    return 0;
  for (; *s; s++) {
    if (!isdigit((unsigned char)*s))
      return 0;
  }
  return 1;
}

// value of a digit character in any radix (0-9, a-z, A-Z), or -1
static int _cstrDigit(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'z')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'Z')
    return c - 'A' + 10;
  return -1;
}

// Checks the syntax of an integer in `radix` and returns its magnitude. Signs
// only when [allowSign]; *neg says whether there was a '-'
static Error _cstrMagnitude(const char *src, bool allowSign, int radix,
                            bool *neg, unsigned long long *mag) {
  if (radix < 2 || radix > 36)
    return enew_printf(EINVAL, "radix %d is not between 2 and 36", radix);
  if (!src)
    return enew_printf(EINVAL, "\"(null)\" is not a number");
  const char *p = src;
  *neg = false;
  if (allowSign && (*p == '-' || *p == '+'))
    *neg = *p++ == '-';
  if (!*p)
    return enew_printf(EINVAL, "\"%s\" is not a number", src);
  unsigned long long m = 0;
  bool over = false;
  for (; *p; p++) {
    int d = _cstrDigit(*p);
    if (d < 0 || d >= radix)
      return enew_printf(EINVAL, "\"%s\" is not a number", src);
    if (m > (ULLONG_MAX - (unsigned)d) / (unsigned)radix)
      over = true; // keep scanning: bad syntax is EINVAL even past an overflow
    else
      m = m * (unsigned)radix + (unsigned)d;
  }
  if (over)
    return enew_printf(ERANGE, "\"%s\" is too large", src);
  *mag = m;
  return eok();
}

Error cstr_to_sizet_ex(const char *src, size_t *dst, int radix) {
  if (!dst)
    return enew_printf(EINVAL, "dst is null");
  bool neg;
  unsigned long long n;
  Error e = _cstrMagnitude(src, false, radix, &neg, &n);
  if (!e.ok)
    return e;
  if (n > SIZE_MAX)
    return enew_printf(ERANGE, "\"%s\" is too large", src);
  *dst = (size_t)n;
  return eok();
}

Error cstr_to_sizet(const char *src, size_t *dst) {
  return cstr_to_sizet_ex(src, dst, 10);
}

// ---- typed parsers ----

// signed: the magnitude must fit MAX (or MAX + 1 when negative)
#define CSTR_SIGNED_(T, N, MIN, MAX)                                           \
  Error cstr_to_##N##_ex(const char *src, T *dst, int radix) {                 \
    if (!dst)                                                                  \
      return enew_printf(EINVAL, "dst is null");                               \
    bool neg;                                                                  \
    unsigned long long mag;                                                    \
    Error e = _cstrMagnitude(src, true, radix, &neg, &mag);                    \
    if (!e.ok)                                                                 \
      return e;                                                                \
    unsigned long long limit = (unsigned long long)(MAX) + (neg ? 1 : 0);      \
    if (mag > limit)                                                           \
      return enew_printf(ERANGE, "\"%s\" is out of range for " #T, src);       \
    *dst = neg ? (T)(-(long long)(mag - 1) - 1) : (T)mag;                      \
    return eok();                                                              \
  }                                                                            \
  Error cstr_to_##N(const char *src, T *dst) {                                 \
    return cstr_to_##N##_ex(src, dst, 10);                                     \
  }
#define CSTR_UNSIGNED_(T, N, MAX)                                              \
  Error cstr_to_##N##_ex(const char *src, T *dst, int radix) {                 \
    if (!dst)                                                                  \
      return enew_printf(EINVAL, "dst is null");                               \
    bool neg;                                                                  \
    unsigned long long mag;                                                    \
    Error e = _cstrMagnitude(src, false, radix, &neg, &mag);                   \
    if (!e.ok)                                                                 \
      return e;                                                                \
    if (mag > (MAX))                                                           \
      return enew_printf(ERANGE, "\"%s\" is out of range for " #T, src);       \
    *dst = (T)mag;                                                             \
    return eok();                                                              \
  }                                                                            \
  Error cstr_to_##N(const char *src, T *dst) {                                 \
    return cstr_to_##N##_ex(src, dst, 10);                                     \
  }
CSTR_SIGNED_(short, short, SHRT_MIN, SHRT_MAX)
CSTR_UNSIGNED_(unsigned short, ushort, USHRT_MAX)
CSTR_SIGNED_(int, int, INT_MIN, INT_MAX)
CSTR_UNSIGNED_(unsigned, uint, UINT_MAX)
CSTR_SIGNED_(long, long, LONG_MIN, LONG_MAX)
CSTR_UNSIGNED_(unsigned long, ulong, ULONG_MAX)
CSTR_SIGNED_(long long, llong, LLONG_MIN, LLONG_MAX)
CSTR_UNSIGNED_(unsigned long long, ullong, ULLONG_MAX)
#undef CSTR_SIGNED_
#undef CSTR_UNSIGNED_

// float syntax: strtod also takes leading spaces and hex floats; we don't
static Error _cstrFloatSyntax(const char *src) {
  if (!src)
    return enew_printf(EINVAL, "\"(null)\" is not a number");
  const char *p = src;
  if (*p == '-' || *p == '+')
    p++;
  if (!*p || isspace((unsigned char)*p) ||
      (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')))
    return enew_printf(EINVAL, "\"%s\" is not a number", src);
  return eok();
}

Error cstr_to_double(const char *src, double *dst) {
  if (!dst)
    return enew_printf(EINVAL, "dst is null");
  Error e = _cstrFloatSyntax(src);
  if (!e.ok)
    return e;
  errno = 0;
  char *end;
  double v = strtod(src, &end);
  if (end == src || *end)
    return enew_printf(EINVAL, "\"%s\" is not a number", src);
  if (errno == ERANGE && isinf(v)) // underflow is fine, overflow isn't
    return enew_printf(ERANGE, "\"%s\" is out of range for double", src);
  *dst = v;
  return eok();
}

Error cstr_to_float(const char *src, float *dst) {
  if (!dst)
    return enew_printf(EINVAL, "dst is null");
  Error e = _cstrFloatSyntax(src);
  if (!e.ok)
    return e;
  errno = 0;
  char *end;
  float v = strtof(src, &end);
  if (end == src || *end)
    return enew_printf(EINVAL, "\"%s\" is not a number", src);
  if (errno == ERANGE && isinf(v))
    return enew_printf(ERANGE, "\"%s\" is out of range for float", src);
  *dst = v;
  return eok();
}

Error cstr_to_bool(const char *src, _Bool *dst) {
  if (!dst)
    return enew_printf(EINVAL, "dst is null");
  if (src && !strcmp(src, "true"))
    *dst = 1;
  else if (src && !strcmp(src, "false"))
    *dst = 0;
  else
    return enew_printf(EINVAL, "\"%s\" is not true or false", src ? src : "(null)");
  return eok();
}

PRINTF_LIKE(3, 0)
static Error _vsformat(char *s, size_t n, const char *fmt, va_list argp) {
  int len = vsnprintf(s, n, fmt, argp);
  if (len < 0)
    return enew_printf(EINVAL, "unable to format \"%s\"", fmt);
  if ((size_t)len >= n)
    return enew_printf(ENOSPC, "output needs %d bytes but only %zu fit", len, n);
  return eok();
}

Error cstr_printf(char **out, const char *fmt, ...) {
  if (!out)
    return enew_printf(EINVAL, "out is null");
  *out = NULL;
  va_list argp;
  va_start(argp, fmt);
  int n = vsnprintf(NULL, 0, fmt, argp);
  va_end(argp);
  if (n < 0)
    return enew_printf(EINVAL, "unable to format \"%s\"", fmt);

  char *s = malloc((size_t)n + 1);
  if (!s)
    return enew_printf(ENOMEM, "unable to allocate %d bytes for \"%s\"", n + 1, fmt);

  va_start(argp, fmt);
  Error e = _vsformat(s, (size_t)n + 1, fmt, argp);
  va_end(argp);
  if (!e.ok) {
    free(s);
    return e;
  }
  *out = s;
  return eok();
}

Error cstr_sprintf(char *s, size_t n, const char *fmt, ...) {
  if (!s && n)
    return enew_printf(EINVAL, "s is null");
  va_list argp;
  va_start(argp, fmt);
  Error e = _vsformat(s, n, fmt, argp);
  va_end(argp);
  return e;
}

static Error _cstrCount(void *ctx, const char *buf, size_t n) {
  (void)buf;
  *(size_t *)ctx += n;
  return eok();
}

Error cstr_format_(char **out, const char *fmt, const FormatArg *args,
                   size_t nargs) {
  if (!out)
    return enew_printf(EINVAL, "out is null");
  *out = NULL;
  size_t n = 0;
  Error e = io_format((Writer){_cstrCount, &n}, fmt, args, nargs);
  if (!e.ok)
    return e;
  char *s = malloc(n + 1);
  if (!s)
    return enew_printf(ENOMEM, "unable to allocate %zu bytes for \"%s\"", n + 1,
                       fmt);
  Scratch sc = Scratch_init(s, n + 1);
  e = io_format(Scratch_writer(&sc), fmt, args, nargs);
  if (!e.ok) {
    free(s);
    return e;
  }
  *out = s;
  return eok();
}

Error cstr_sformat_(char *s, size_t n, const char *fmt, const FormatArg *args,
                    size_t nargs) {
  if (!s && n)
    return enew_printf(EINVAL, "s is null");
  if (!n)
    return enew_printf(ENOSPC, "no room for any output");
  Scratch sc = Scratch_init(s, n);
  return io_format(Scratch_writer(&sc), fmt, args, nargs);
}

// One unit of `{:?}` output: a valid UTF-8 sequence (passed through), or a
// single byte, escaped. Returns the source bytes consumed; the text goes in
// out[0..*outn)
static size_t _cstrDbgUnit(const unsigned char *p, size_t n, char out[4],
                       size_t *outn) {
  unsigned char c = p[0];
  size_t k = 0;
  switch (c) {
  case 0:    memcpy(out, "\\0", 2); *outn = 2; return 1;
  case '\n': memcpy(out, "\\n", 2); *outn = 2; return 1;
  case '\r': memcpy(out, "\\r", 2); *outn = 2; return 1;
  case '\t': memcpy(out, "\\t", 2); *outn = 2; return 1;
  case '\\': memcpy(out, "\\\\", 2); *outn = 2; return 1;
  case '"':  memcpy(out, "\\\"", 2); *outn = 2; return 1;
  }
  if (c < 0x20 || c == 0x7f) {
    static const char hex[] = "0123456789abcdef";
    out[0] = '\\', out[1] = 'x', out[2] = hex[c >> 4], out[3] = hex[c & 15];
    *outn = 4;
    return 1;
  }
  if (c >= 0x80) { // valid UTF-8 (no overlongs, surrogates or > U+10FFFF)?
    size_t len = c >= 0xC2 && c <= 0xDF ? 2 : (c & 0xF0) == 0xE0 ? 3
               : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    if (len && len <= n) {
      int ok = 1;
      for (size_t i = 1; i < len; i++)
        ok &= (p[i] & 0xC0) == 0x80;
      if (ok && c == 0xE0) ok = p[1] >= 0xA0;
      if (ok && c == 0xED) ok = p[1] <= 0x9F;
      if (ok && c == 0xF0) ok = p[1] >= 0x90;
      if (ok && c == 0xF4) ok = p[1] <= 0x8F;
      if (ok) {
        memcpy(out, p, len);
        *outn = len;
        return len;
      }
    }
    static const char hex[] = "0123456789abcdef";
    out[0] = '\\', out[1] = 'x', out[2] = hex[c >> 4], out[3] = hex[c & 15];
    *outn = 4;
    return 1;
  }
  out[k++] = (char)c;
  *outn = k;
  return 1;
}

// Walks the first `limit` bytes of src[0..n) (never splitting a UTF-8 sequence)
// counting the output characters (not the quotes), and writes them if `w` is
// non-NULL. *used is the source bytes covered
static Error _cstrDbgWalk(Writer *w, const char *src, size_t n, size_t limit,
                      size_t *chars, size_t *used) {
  const unsigned char *p = (const unsigned char *)src;
  char buf[64];
  size_t bn = 0, i = 0, cc = 0;
  while (i < n) {
    char u[4];
    size_t un;
    size_t k = _cstrDbgUnit(p + i, n - i, u, &un);
    if (i + k > limit)
      break;
    i += k;
    // an escape is un characters; a UTF-8 sequence is one
    cc += (u[0] == '\\' && un >= 2) ? un : 1;
    if (w) {
      if (bn + un > sizeof buf) {
        Error e = Wwrite(*w, buf, bn);
        if (!e.ok)
          return e;
        bn = 0;
      }
      memcpy(buf + bn, u, un);
      bn += un;
    }
  }
  *chars = cc;
  *used = i;
  if (w && bn)
    return Wwrite(*w, buf, bn);
  return eok();
}

Error cstr_debug(Writer w, const char *src, size_t n, FormatSpec spec) {
  size_t limit = spec.hasPrecision ? (size_t)spec.precision : n;
  size_t chars, used;
  Error e = _cstrDbgWalk(NULL, src, n, limit, &chars, &used);
  if (!e.ok)
    return e;
  int cut = used < n;
  chars += 2 + (cut ? 3 : 0); // the quotes, and the `...`
  size_t pad = (size_t)spec.width > chars ? (size_t)spec.width - chars : 0;
  char align = spec.align ? spec.align : '<';
  size_t before = align == '>' ? pad : align == '^' ? pad / 2 : 0;
  char fill = spec.fill ? spec.fill : ' ';
  e = io_fill(w, fill, before);
  if (e.ok)
    e = Wputc(w, '"');
  if (e.ok)
    e = _cstrDbgWalk(&w, src, n, limit, &chars, &used);
  if (e.ok)
    e = Wputc(w, '"');
  if (e.ok && cut)
    e = Wputs(w, "...");
  if (e.ok)
    e = io_fill(w, fill, pad - before);
  return e;
}

int zstr_isdigits(zstr z) {
  if (!z.p || z.len <= 0)
    return 0;
  for (int i = 0; i < z.len; i++) {
    if (!isdigit((unsigned char)z.p[i]))
      return 0;
  }
  return 1;
}

// A NUL-terminated copy of `z` for the cstr parsers: in `stack` if it fits,
// else malloc'd (`*out != stack`, free it). `*out` is NULL for a NULL `z.p`. A
// NUL inside `z` is EINVAL: the parser would stop there and accept a prefix
static Error _zstrCopy(zstr z, char *stack, size_t cap, char **out) {
  *out = NULL;
  if (!z.p)
    return eok();
  size_t n = z.len > 0 ? (size_t)z.len : 0;
  if (memchr(z.p, 0, n))
    return enew_printf(EINVAL, "a number can't contain a NUL byte");
  char *s = n < cap ? stack : malloc(n + 1);
  if (!s)
    return enew_printf(ENOMEM, "unable to allocate %zu bytes", n + 1);
  memcpy(s, z.p, n);
  s[n] = 0;
  *out = s;
  return eok();
}

#define ZSTR_TO_(T, N)                                                         \
  Error zstr_to_##N(zstr z, T *dst) {                                          \
    char stack[64], *s;                                                        \
    Error e = _zstrCopy(z, stack, sizeof stack, &s);                           \
    if (!e.ok)                                                                 \
      return e;                                                                \
    e = cstr_to_##N(s, dst);                                                   \
    if (s != stack)                                                            \
      free(s);                                                                 \
    return e;                                                                  \
  }
CSTR_TO_TYPES(ZSTR_TO_)
#undef ZSTR_TO_

#define ZSTR_TO_EX_(T, N)                                                      \
  Error zstr_to_##N##_ex(zstr z, T *dst, int radix) {                          \
    char stack[64], *s;                                                        \
    Error e = _zstrCopy(z, stack, sizeof stack, &s);                           \
    if (!e.ok)                                                                 \
      return e;                                                                \
    e = cstr_to_##N##_ex(s, dst, radix);                                       \
    if (s != stack)                                                            \
      free(s);                                                                 \
    return e;                                                                  \
  }
CSTR_TO_INT_TYPES(ZSTR_TO_EX_)
#undef ZSTR_TO_EX_

Error zstr_to_sizet_ex(zstr z, size_t *dst, int radix) {
  char stack[64], *s;
  Error e = _zstrCopy(z, stack, sizeof stack, &s);
  if (!e.ok)
    return e;
  e = cstr_to_sizet_ex(s, dst, radix);
  if (s != stack)
    free(s);
  return e;
}

Error zstr_to_sizet(zstr z, size_t *dst) {
  return zstr_to_sizet_ex(z, dst, 10);
}

int zstrcmp(zstr a, zstr b) {
  size_t an = a.p && a.len > 0 ? (size_t)a.len : 0;
  size_t bn = b.p && b.len > 0 ? (size_t)b.len : 0;
  int c = memcmp(an && bn ? a.p : "", an && bn ? b.p : "", an < bn ? an : bn);
  if (c)
    return c;
  return an < bn ? -1 : an > bn;
}

int zcstrcmp(zstr z, const char *s) {
  return zstrcmp(z, (zstr){s ? (int)strlen(s) : 0, (char *)s});
}

// Shared by zstrchr and zstrstr: `at` is where the `dn`-byte delimiter was
// found in `*s`, or NULL if it wasn't (the rest is then the last token)
static Error _zstrSplit(zstr *s, const char *at, size_t dn, zstr *tok) {
  size_t n = s->len > 0 ? (size_t)s->len : 0;
  if (!s->p || n == 0) {
    *tok = (zstr){0, NULL};
    return enew_printf(ENOENT, "no more tokens");
  }
  char *p = s->p;
  if (!at) {
    *tok = (zstr){(int)n, p};
    *s = (zstr){0, p + n};
    return eok();
  }
  size_t used = (size_t)(at - p) + dn;
  *tok = (zstr){(int)(at - p), p};
  *s = (zstr){(int)(n - used), p + used};
  return eok();
}

Error zstrchr(zstr *s, int c, zstr *tok) {
  if (!s || !tok)
    return enew_printf(EINVAL, "zstrchr needs a string and a token");
  size_t n = s->len > 0 ? (size_t)s->len : 0;
  const char *at = s->p && n ? memchr(s->p, (unsigned char)c, n) : NULL;
  return _zstrSplit(s, at, 1, tok);
}

static int _zstrIsDelim(const char *delims, char c) {
  return c && strchr(delims, c) != NULL;
}

Error zstrtok(zstr *s, const char *delims, zstr *tok) {
  if (!s || !tok || !delims)
    return enew_printf(EINVAL, "zstrtok needs a string, a token and delimiters");
  size_t n = s->p && s->len > 0 ? (size_t)s->len : 0, i = 0;
  while (i < n && _zstrIsDelim(delims, s->p[i]))
    i++;
  if (i == n) {
    if (s->p)
      *s = (zstr){0, s->p + n};
    *tok = (zstr){0, NULL};
    return enew_printf(ENOENT, "no more tokens");
  }
  size_t j = i;
  while (j < n && !_zstrIsDelim(delims, s->p[j]))
    j++;
  char *p = s->p;
  size_t used = j < n ? j + 1 : j;
  *tok = (zstr){(int)(j - i), p + i};
  *s = (zstr){(int)(n - used), p + used};
  return eok();
}

Error zstrstr(zstr *s, const char *delim, zstr *tok) {
  if (!s || !tok || !delim || !*delim)
    return enew_printf(EINVAL, "zstrstr needs a string, a token and a delimiter");
  size_t n = s->len > 0 ? (size_t)s->len : 0, dn = strlen(delim);
  const char *at = NULL;
  if (s->p && n >= dn) {
    for (size_t i = 0; i + dn <= n; i++) {
      if (s->p[i] == delim[0] && memcmp(s->p + i, delim, dn) == 0) {
        at = s->p + i;
        break;
      }
    }
  }
  return _zstrSplit(s, at, dn, tok);
}

Error zstr_format(Writer w, const zstr *v, FormatSpec spec) {
  if (spec.type != 0 && spec.type != 's' && spec.type != '?')
    return enew_printf(EINVAL, "'%c' is not a format for zstr", spec.type);
  if (spec.type == '?')
    return cstr_debug(w, v && v->p && v->len > 0 ? v->p : "",
                      v && v->p && v->len > 0 ? (size_t)v->len : 0, spec);
  const char *str = v && v->p && v->len > 0 ? v->p : "";
  size_t n = v && v->p && v->len > 0 ? (size_t)v->len : 0, chars;
  if (spec.hasPrecision) { // keep at most `precision` characters
    size_t i = 0;
    chars = 0;
    while (i < n && chars < (size_t)spec.precision) {
      i++;
      while (i < n && ((unsigned char)str[i] & 0xC0) == 0x80)
        i++;
      chars++;
    }
    n = i;
  } else {
    chars = io_utf8Chars(str, n);
  }
  return io_emit(w, spec, "", 0, str, n, chars, '<', false);
}

#endif // MOLKIE_CSTR_IMPL

// Tests: compiled where MTEST (all modules) or MOLKIE_CSTR_TEST (just this one)
// is defined. Needs MOLKIE_CSTR_IMPL and
// MOLKIE_ERR_IMPL in the same program.
#if (defined(MTEST) || defined(MOLKIE_CSTR_TEST)) && !defined(MOLKIE_CSTR_TESTS)
#define MOLKIE_CSTR_TESTS
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"

static void cstr_to_radix(void) {
  int i;
  assert(cstr_to_int_ex("ff", &i, 16).ok && i == 255);
  assert(cstr_to_int_ex("FF", &i, 16).ok && i == 255);
  assert(cstr_to_int_ex("-101", &i, 2).ok && i == -5);
  assert(cstr_to_int_ex("z", &i, 36).ok && i == 35);
  assert(cstr_to_int_ex("777", &i, 8).ok && i == 511);
  assert(cstr_to_int_ex("12", &i, 10).ok && i == 12);
  i = 7;
  assert(cstr_to_int_ex("12", &i, 2).code == EINVAL && i == 7); // 2 not a bit
  assert(cstr_to_int_ex("0xff", &i, 16).code == EINVAL);          // no prefix
  assert(cstr_to_int_ex("ff", &i, 1).code == EINVAL);
  assert(cstr_to_int_ex("ff", &i, 37).code == EINVAL);
  assert(cstr_to_int_ex("ff", &i, 0).code == EINVAL);
  assert(cstr_to_int_ex("", &i, 16).code == EINVAL);
  assert(cstr_to_int_ex("-", &i, 16).code == EINVAL);
  assert(cstr_to_int_ex(NULL, &i, 16).code == EINVAL);
  assert(cstr_to_int_ex("1", NULL, 16).code == EINVAL);
  assert(cstr_to_int_ex("7fffffff", &i, 16).ok && i == INT_MAX);
  assert(cstr_to_int_ex("-80000000", &i, 16).ok && i == INT_MIN);
  assert(cstr_to_int_ex("80000000", &i, 16).code == ERANGE);
  unsigned long long u;
  assert(cstr_to_ullong_ex("ffffffffffffffff", &u, 16).ok && u == ULLONG_MAX);
  assert(cstr_to_ullong_ex("10000000000000000", &u, 16).code == ERANGE);
  assert(cstr_to_ullong_ex("1g0000000000000000", &u, 16).code == EINVAL);
  size_t n;
  assert(cstr_to_sizet_ex("zz", &n, 36).ok && n == 1295);
  assert(cstr_to_sizet_ex("-1", &n, 10).code == EINVAL);
  zstr z = {3, "ff!"};
  z.len = 2;
  assert(zstr_to_int_ex(z, &i, 16).ok && i == 255);
  assert(zstr_to_sizet_ex(z, &n, 16).ok && n == 255);
  z.len = 3;
  assert(zstr_to_int_ex(z, &i, 16).code == EINVAL);
}

static void cstr_to_ints(void) {
  int i = 7;
  assert(cstr_to_int("-42", &i).ok && i == -42);
  assert(cstr_to_int("+5", &i).ok && i == 5);
  assert(cstr_to_int("-2147483648", &i).ok && i == INT_MIN);
  assert(cstr_to_int("2147483647", &i).ok && i == INT_MAX);
  i = 7;
  Error e = cstr_to_int("2147483648", &i); // one past
  assert(!e.ok && e.code == ERANGE && i == 7);
  e = cstr_to_int("-2147483649", &i);
  assert(!e.ok && e.code == ERANGE && i == 7);
  const char *bad[] = {"", "-", "+", " 1", "1 ", "1x", "0x10", "1.5", "--1", "-+1", "1e3"};
  for (size_t k = 0; k < sizeof bad / sizeof *bad; k++) {
    e = cstr_to_int(bad[k], &i);
    assert(!e.ok && e.code == EINVAL && i == 7);
  }
  assert(cstr_to_int(NULL, &i).code == EINVAL);
  assert(cstr_to_int("1", NULL).code == EINVAL);

  unsigned u = 7;
  assert(cstr_to_uint("4294967295", &u).ok && u == UINT_MAX);
  assert(cstr_to_uint("4294967296", &u).code == ERANGE);
  assert(cstr_to_uint("-1", &u).code == EINVAL); // no sign on unsigned
  assert(cstr_to_uint("+1", &u).code == EINVAL);
  assert(u == UINT_MAX);

  short sh;
  assert(cstr_to_short("-32768", &sh).ok && sh == SHRT_MIN);
  assert(cstr_to_short("32768", &sh).code == ERANGE);
  unsigned short us;
  assert(cstr_to_ushort("65535", &us).ok && us == 65535);
  assert(cstr_to_ushort("65536", &us).code == ERANGE);

  long long ll;
  assert(cstr_to_llong("-9223372036854775808", &ll).ok && ll == LLONG_MIN);
  assert(cstr_to_llong("9223372036854775808", &ll).code == ERANGE);
  assert(cstr_to_llong("99999999999999999999999", &ll).code == ERANGE);
  unsigned long long ull;
  assert(cstr_to_ullong("18446744073709551615", &ull).ok && ull == ULLONG_MAX);
  assert(cstr_to_ullong("18446744073709551616", &ull).code == ERANGE);
  long l;
  assert(cstr_to_long("-1", &l).ok && l == -1);
  unsigned long ul;
  assert(cstr_to_ulong("12", &ul).ok && ul == 12);
}

static void cstr_to_floats(void) {
  double d = 7;
  assert(cstr_to_double("1.5", &d).ok && d == 1.5);
  assert(cstr_to_double("-2e3", &d).ok && d == -2000);
  assert(cstr_to_double("+.5", &d).ok && d == 0.5);
  assert(cstr_to_double("5.", &d).ok && d == 5);
  assert(cstr_to_double("0.1", &d).ok && d == 0.1);
  assert(cstr_to_double("1e-400", &d).ok && d == 0); // underflow rounds to 0
  assert(cstr_to_double("inf", &d).ok && isinf(d));
  assert(cstr_to_double("nan", &d).ok && isnan(d));
  d = 7;
  Error e = cstr_to_double("1e999", &d);
  assert(!e.ok && e.code == ERANGE && d == 7);
  const char *bad[] = {"", "-", " 1", "1 ", "1x", "0x1p3", "0X10", "1e", ".", "e5"};
  for (size_t k = 0; k < sizeof bad / sizeof *bad; k++) {
    e = cstr_to_double(bad[k], &d);
    assert(!e.ok && e.code == EINVAL && d == 7);
  }
  float f = 7;
  assert(cstr_to_float("0.25", &f).ok && f == 0.25f);
  assert(cstr_to_float("1e39", &f).code == ERANGE && f == 0.25f);
  assert(cstr_to_float("x", &f).code == EINVAL);
}

static void cstr_to_bools(void) {
  _Bool b = 0;
  assert(cstr_to_bool("true", &b).ok && b);
  assert(cstr_to_bool("false", &b).ok && !b);
  b = 1;
  const char *bad[] = {"", "True", "TRUE", "1", "0", " true", "true ", "yes"};
  for (size_t k = 0; k < sizeof bad / sizeof *bad; k++) {
    Error e = cstr_to_bool(bad[k], &b);
    assert(!e.ok && e.code == EINVAL && b == 1);
  }
  assert(cstr_to_bool(NULL, &b).code == EINVAL);
}

static void cstr_to_generic(void) {
  int i;
  unsigned long long ull;
  size_t n;
  double d;
  float f;
  _Bool b;
  short s;
  assert(cstr_to("-3", &i).ok && i == -3);
  assert(cstr_to("7", &ull).ok && ull == 7);
  assert(cstr_to("8", &n).ok && n == 8); // size_t is one of the unsigned types
  assert(cstr_to("2.5", &d).ok && d == 2.5);
  assert(cstr_to("2.5", &f).ok && f == 2.5f);
  assert(cstr_to("true", &b).ok && b);
  assert(cstr_to("40000", &s).code == ERANGE);
}

static void cstr_digits(void) {
  assert(cstr_isdigits("0123"));
  assert(!cstr_isdigits(""));
  assert(!cstr_isdigits(NULL));
  assert(!cstr_isdigits("12a"));
  assert(!cstr_isdigits("-1"));
}

static void cstr_sizet(void) {
  size_t n = 7;
  assert(cstr_to_sizet("1234", &n).ok);
  ASSERT_EQ(n, 1234);
  Error e = cstr_to_sizet("12x", &n);
  assert(!e.ok);
  ASSERT_EQ(e.code, EINVAL);
  ASSERT_EQ(n, 1234); // untouched on error
  e = cstr_to_sizet("99999999999999999999999999", &n);
  assert(!e.ok);
  ASSERT_EQ(e.code, ERANGE);
  ASSERT_EQ(n, 1234);
}

static void cstr_null_args(void) {
  size_t n;
  Error e = cstr_to_sizet("12", NULL);
  assert(!e.ok);
  ASSERT_EQ(e.code, EINVAL);
  e = cstr_to_sizet(NULL, &n);
  assert(!e.ok);
  e = cstr_printf(NULL, "x");
  assert(!e.ok);
  ASSERT_EQ(e.code, EINVAL);
  e = cstr_sprintf(NULL, 4, "x");
  assert(!e.ok);
  ASSERT_EQ(e.code, EINVAL);
}

static void cstr_formats(void) {
  char *s = NULL;
  assert(cstr_printf(&s, "%s-%d", "ab", 5).ok);
  assert(s && !strcmp(s, "ab-5"));
  free(s);

  char buf[6];
  assert(cstr_sprintf(buf, sizeof buf, "%d", 12345).ok);
  assert(!strcmp(buf, "12345"));
  Error e = cstr_sprintf(buf, sizeof buf, "%d", 123456);
  assert(!e.ok);
  ASSERT_EQ(e.code, ENOSPC);
  assert(buf[sizeof buf - 1] == 0); // still NUL-terminated
}

static void cstr_formats_braces(void) {
  char *s = NULL;
  assert(cstr_format(&s, "{}-{:>3}", "ab", 5).ok);
  assert(s && !strcmp(s, "ab-  5"));
  free(s);
  assert(cstr_format(&s, "plain 100%").ok);
  assert(!strcmp(s, "plain 100%"));
  free(s);

  Error e = cstr_format(&s, "{} {}", 1); // bad format: s stays NULL
  assert(!e.ok && s == NULL);
  ASSERT_EQ(e.code, EINVAL);
  efree(&e);
  e = cstr_format(NULL, "x");
  ASSERT_EQ(e.code, EINVAL);

  char buf[6];
  assert(cstr_sformat(buf, sizeof buf, "{}", 12345).ok);
  assert(!strcmp(buf, "12345"));
  e = cstr_sformat(buf, sizeof buf, "{}", 123456);
  assert(!e.ok);
  ASSERT_EQ(e.code, ENOSPC);
  assert(buf[sizeof buf - 1] == 0); // still NUL-terminated
  e = cstr_sformat(NULL, 4, "x");
  ASSERT_EQ(e.code, EINVAL);
  e = cstr_sformat(buf, 0, "x");
  ASSERT_EQ(e.code, ENOSPC);
}

static Error zstr_capture(void *p, const char *b, size_t n) {
  struct {
    char buf[8];
    size_t n;
  } *c = p;
  memcpy(c->buf + c->n, b, n);
  c->n += n;
  return eok();
}

static void cstr_zstr_format(void) {
#define ZCHECK(want, ...)                                                      \
  do {                                                                         \
    char b_[64];                                                               \
    Scratch sc_ = Scratch_init(b_, sizeof b_);                                 \
    Error e_ = io_fprint(Scratch_writer(&sc_), __VA_ARGS__);                   \
    assert(e_.ok && !strcmp(b_, want));                                        \
  } while (0)
  char raw[] = {'a', 'b', 'c', 'd'}; // no NUL: len must bound the read
  zstr z = {3, raw};
  ZCHECK("abc", "{}", &z);
  ZCHECK("[  abc]", "[{:>5}]", &z);
  ZCHECK("[abc  ]", "[{:5}]", &z);
  ZCHECK("[*abc*]", "[{:*^5}]", &z);
  ZCHECK("ab", "{:.2}", &z);
  const zstr *cz = &z;
  ZCHECK("abc!", "{}!", cz);
  zstr u = {4, "h\xC3\xA9y"}; // é counts as one character
  ZCHECK("[ h\xC3\xA9y]", "[{:>4}]", &u);
  ZCHECK("h\xC3\xA9", "{:.2}", &u);
  zstr e0 = {0, raw}, neg = {-1, raw}, nul = {5, NULL};
  ZCHECK("[]", "[{}]", &e0);
  ZCHECK("[]", "[{}]", &neg);
  ZCHECK("[]", "[{}]", &nul);
  ZCHECK("[  ]", "[{:2}]", &nul);
  // stops nowhere near a NUL: the NUL is part of the string
  zstr w = {3, "a\0b"};
  struct {
    char buf[8];
    size_t n;
  } cap = {{0}, 0};
  Writer cw = {zstr_capture, &cap};
  assert(io_fprint(cw, "{}", &w).ok);
  assert(cap.n == 3 && !memcmp(cap.buf, "a\0b", 3));
  // {:?}: same debug form as String
  zstr d = {5, "a\0b\n\""};
  ZCHECK("\"a\\0b\\n\\\"\"", "{:?}", &d);
  ZCHECK("[\"a\\0\"...]", "[{:.2?}]", &d);
  ZCHECK("[ \"abc\"]", "[{:>6?}]", &z);
  ZCHECK("\"\"", "{:?}", &nul);
  ZCHECK("\"\"", "{:?}", &neg);
  char b2[16];
  Scratch sc2 = Scratch_init(b2, sizeof b2);
  assert(io_fprint(Scratch_writer(&sc2), "{:d}", &z).code == EINVAL);
#undef ZCHECK
}

static void cstr_zstr_split(void) {
  char buf[] = "123;456;;789";
  zstr s = {(int)strlen(buf), buf}, t;
  int v;
  assert(zstrchr(&s, ';', &t).ok && t.len == 3 && t.p == buf);
  assert(zstr_to_int(t, &v).ok && v == 123 && s.len == 8 && s.p == buf + 4);
  assert(zstrchr(&s, ';', &t).ok && zstr_to_int(t, &v).ok && v == 456);
  assert(zstrchr(&s, ';', &t).ok && t.len == 0 && s.len == 3);
  assert(zstrchr(&s, ';', &t).ok && zstr_to_int(t, &v).ok && v == 789);
  assert(s.len == 0);
  assert(zstrchr(&s, ';', &t).code == ENOENT && t.len == 0);
  zstr tr = {2, "a;"};
  assert(zstrchr(&tr, ';', &t).ok && t.len == 1);
  assert(zstrchr(&tr, ';', &t).code == ENOENT);
  zstr nul = {3, "a\0b"};
  assert(zstrchr(&nul, 'x', &t).ok && t.len == 3 && nul.len == 0);
  zstr al = {3, "a,b"};
  assert(zstrchr(&al, ',', &al).ok && al.len == 1 && al.p[0] == 'b');
  assert(zstrchr(NULL, ',', &t).code == EINVAL);
  assert(zstrchr(&al, ',', NULL).code == EINVAL);
  zstr n0 = {3, NULL};
  assert(zstrchr(&n0, ',', &t).code == ENOENT);

  zstr w = {10, "a, b, , cd"};
  assert(zstrstr(&w, ", ", &t).ok && t.len == 1 && t.p[0] == 'a');
  assert(zstrstr(&w, ", ", &t).ok && t.len == 1 && t.p[0] == 'b');
  assert(zstrstr(&w, ", ", &t).ok && t.len == 0);
  assert(zstrstr(&w, ", ", &t).ok && t.len == 2 && w.len == 0);
  assert(zstrstr(&w, ", ", &t).code == ENOENT);
  zstr cut = {2, "a, b"}; // len cuts the delimiter off: not found
  assert(zstrstr(&cut, ", b", &t).ok && t.len == 2 && cut.len == 0);
  zstr c2 = {2, "a,"};
  assert(zstrstr(&c2, ", ", &t).ok && t.len == 2);
  assert(zstrstr(&c2, "", &t).code == EINVAL);
  assert(zstrstr(&c2, NULL, &t).code == EINVAL);
}

static void cstr_zstr_cmp(void) {
  zstr ab = {2, "ab"}, abc = {3, "abc"}, abd = {3, "abd"}, e = {0, NULL};
  assert(zstrcmp(ab, ab) == 0);
  assert(zstrcmp(ab, abc) < 0 && zstrcmp(abc, ab) > 0);
  assert(zstrcmp(abc, abd) < 0 && zstrcmp(abd, abc) > 0);
  assert(zstrcmp(e, e) == 0 && zstrcmp(e, ab) < 0 && zstrcmp(ab, e) > 0);
  zstr neg = {-1, "x"}, nul = {3, NULL};
  assert(zstrcmp(neg, e) == 0 && zstrcmp(nul, e) == 0);
  zstr cut = {2, "abz"}; // len bounds the compare
  assert(zstrcmp(cut, ab) == 0);
  zstr n1 = {3, "a\0b"}, n2 = {3, "a\0c"}; // NUL is data
  assert(zstrcmp(n1, n2) < 0 && zstrcmp(n1, n1) == 0);
  zstr hi = {1, "\xff"}, lo = {1, "a"}; // unsigned order
  assert(zstrcmp(hi, lo) > 0);
}

static void cstr_zcstrcmp(void) {
  zstr ab = {2, "ab"}, e = {0, NULL}, n = {3, "a\0b"};
  assert(zcstrcmp(ab, "ab") == 0);
  assert(zcstrcmp(ab, "abc") < 0 && zcstrcmp(ab, "a") > 0);
  assert(zcstrcmp(e, "") == 0 && zcstrcmp(e, NULL) == 0);
  assert(zcstrcmp(e, "a") < 0 && zcstrcmp(ab, NULL) > 0);
  assert(zcstrcmp(n, "a") > 0);
  zstr cut = {1, "ab"}; // len bounds the compare
  assert(zcstrcmp(cut, "a") == 0);
}

static void cstr_zstr_tok(void) {
  zstr s = {10, "  a, b;;c "}, t;
  assert(zstrtok(&s, " ,;", &t).ok && t.len == 1 && t.p[0] == 'a');
  assert(zstrtok(&s, " ,;", &t).ok && t.len == 1 && t.p[0] == 'b');
  assert(zstrtok(&s, " ,;", &t).ok && t.len == 1 && t.p[0] == 'c');
  assert(s.len == 0);
  assert(zstrtok(&s, " ,;", &t).code == ENOENT && t.len == 0);
  zstr trail = {4, "a;;;"};
  assert(zstrtok(&trail, ";", &t).ok && t.len == 1);
  assert(zstrtok(&trail, ";", &t).code == ENOENT && trail.len == 0);
  zstr only = {3, ",,,"};
  assert(zstrtok(&only, ",", &t).code == ENOENT && only.len == 0);
  zstr none = {5, "ab,cd"};
  assert(zstrtok(&none, "", &t).ok && t.len == 5 && none.len == 0);
  zstr nul = {3, "a\0b"}; // NUL is data even though strchr("..", 0) matches
  assert(zstrtok(&nul, ",", &t).ok && t.len == 3);
  zstr cut = {2, "a,b"}; // len bounds the search
  assert(zstrtok(&cut, ",", &t).ok && t.len == 1 && cut.len == 0);
  zstr al = {5, "x y z"};
  assert(zstrtok(&al, " ", &al).ok && al.len == 3 && al.p[0] == 'y');
  zstr e0 = {0, NULL};
  assert(zstrtok(&e0, ",", &t).code == ENOENT);
  assert(zstrtok(NULL, ",", &t).code == EINVAL);
  assert(zstrtok(&s, ",", NULL).code == EINVAL);
  assert(zstrtok(&s, NULL, &t).code == EINVAL);
}

static void cstr_zstr_to(void) {
  char raw[] = {'1', '2', '3', '4'}; // no NUL
  size_t n = 0;
  assert(zstr_to_sizet((zstr){3, raw}, &n).ok && n == 123);
  int i = 0;
  assert(zstr_to_int((zstr){4, "-42x"}, &i).code == EINVAL && i == 0);
  assert(zstr_to_int((zstr){3, "-42x"}, &i).ok && i == -42);
  assert(zstr_to(((zstr){2, raw}), &i).ok && i == 12);
  unsigned u = 0;
  assert(zstr_to(((zstr){4, raw}), &u).ok && u == 1234);
  double d = 0;
  assert(zstr_to(((zstr){6, "1.5e2!"}), &d).code == EINVAL);
  assert(zstr_to(((zstr){5, "1.5e2!"}), &d).ok && d == 150.0);
  bool b = false;
  assert(zstr_to(((zstr){4, "true!"}), &b).ok && b);
  assert(zstr_to(((zstr){5, "true!"}), &b).code == EINVAL);
  short sh = 7;
  assert(zstr_to(((zstr){5, "99999"}), &sh).code == ERANGE && sh == 7);
  // a NUL inside is not a number, not a shorter number
  assert(zstr_to_int((zstr){3, "1\0" "2"}, &i).code == EINVAL);
  // empty, NULL, bad dst
  assert(zstr_to_int((zstr){0, raw}, &i).code == EINVAL);
  assert(zstr_to_int((zstr){-1, raw}, &i).code == EINVAL);
  assert(zstr_to_int((zstr){3, NULL}, &i).code == EINVAL);
  assert(zstr_to_sizet((zstr){3, NULL}, &n).code == EINVAL);
  assert(zstr_to_int((zstr){3, raw}, NULL).code == EINVAL);
  // longer than the stack copy
  char big[200];
  memset(big, '0', sizeof big);
  big[199] = '7';
  assert(zstr_to_sizet((zstr){200, big}, &n).ok && n == 7);
  assert(zstr_to_int((zstr){200, big}, &i).ok && i == 7);
  big[0] = 'x';
  assert(zstr_to_int((zstr){200, big}, &i).code == EINVAL);
  assert(zstr_isdigits((zstr){3, raw}));
  assert(zstr_isdigits((zstr){1, "7x"}));
  assert(!zstr_isdigits((zstr){2, "7x"}));
  assert(!zstr_isdigits((zstr){0, raw}));
  assert(!zstr_isdigits((zstr){3, NULL}));
  assert(!zstr_isdigits((zstr){2, "7\0"}));
}

static int cstr_tests(void) {
  static const TestCase tests[] = {
      T(cstr_digits),
      T(cstr_sizet),
      T(cstr_to_radix),
      T(cstr_to_ints),
      T(cstr_to_floats),
      T(cstr_to_bools),
      T(cstr_to_generic),
      T(cstr_formats),
      T(cstr_formats_braces),
      T(cstr_null_args),
      T(cstr_zstr_format),
      T(cstr_zstr_split),
      T(cstr_zstr_cmp),
      T(cstr_zcstrcmp),
      T(cstr_zstr_tok),
      T(cstr_zstr_to),
  };
  size_t n = sizeof tests / sizeof *tests, passed = 0;
  for (size_t i = 0; i < n; i++)
    passed += run_in_child(&tests[i]);
  printf("cstr: %zu/%zu passed\n", passed, n);
  return passed == n;
}

#endif // MTEST
