#ifndef MOLKIE_STR_H
#define MOLKIE_STR_H

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#include "array.h"
#include "attr.h"
#include "cstr.h"
#include "err.h"
#include "io.h"

/// Growable heap string.
/// Invariant: if `buf` is non-null it is always NUL-terminated and
/// `len < cap`, so it is always a valid C string. A zeroed String is empty and
/// valid. `len` does not count the NUL.
typedef struct {
  char *buf;
  size_t len, cap;
} String;

/// an empty string. allocates nothing
String String_empty(void);

/// copies the `n` bytes at `src` into a new string. `buf` is null on alloc
/// failure
String String_from(const char *src, size_t n);

/// copies the C string `src` into a new string. `buf` is null on alloc failure
String String_fromc(const char *src);

/// copies the `z.len` bytes of `z` (NULs included) into a new string. A NULL
/// `z.p` or `len <= 0` gives an empty string. `buf` is null on alloc failure
String String_fromz(zstr z);

/// a `zstr` view of the contents of `s` (`len` bytes, NULs included), for
/// `zstr_to_*` and tokenizing with `zstrchr`. Not a copy: it points into `s`,
/// so it is invalid once `s` is grown, changed or freed. A NULL or
/// buffer-less `s` gives an empty `zstr` (`len` 0, `p` NULL); a `len` over
/// `INT_MAX` is cut to `INT_MAX`
zstr String_zstr(String *s);

// `{}` formatting: pass a String by address, `io_fprint(w, "{:>8}", &s)`. It
// takes the same specs as a `char *` (width, fill, align, `.N` to truncate).
// Don't also list String in IO_FORMAT_TYPES. `{}` prints the contents up to the
// first NUL.
//
// `{:?}` is the debug form: the whole string (`len` bytes, NULs included) in
// double quotes with escapes: \0 \n \r \t \\ \" and \xNN (lowercase hex) for
// other bytes below 0x20 and for 0x7f. Valid UTF-8 passes through unchanged;
// bytes that are not part of a valid sequence become \xNN. `String_from(
// "a\0b", 3)` prints as `"a\0b"`. Width, fill and align (default `<`) apply
// to the whole output and count characters: quotes and each escape sequence
// included, a UTF-8 sequence as one. `.N` shows at most the first N source
// bytes (never splitting a UTF-8 sequence) and, if anything was cut, writes
// `...` after the closing quote. A NULL or buffer-less String prints `""`.
// Any other type char than none, `s` or `?` is EINVAL. (`{:?}` on a plain
// `char *` is EINVAL too: it has no length, so there is nothing a debug form
// would add over `{}`.)
#undef IO_FORMAT_EXT_STR
#define IO_FORMAT_EXT_STR(X) X(String)
IO_FORMAT_DEFINE(String)

/// the contents as a C string. never null, even for an empty String
const char *String_cstr(const String *s);

/// true if `s` has exactly the contents of the C string `other`
int String_eq(const String *s, const char *other);

/// ensure `extra` more bytes (plus the NUL) fit in `s`. returns 0 on error
int String_grow(String *s, size_t extra);

/// appends the char `c` to `s`. returns 0 on error
int String_putc(String *s, char c);

/// appends the `n` bytes at `src` to `s`. returns 0 on error
int String_extend(String *s, const char *src, size_t n);

/// appends the C string `src` to `s`. returns 0 on error
int String_puts(String *s, const char *src);

/// appends printf-style (`%`) formatted text to `s`. returns 0 on error. For
/// `{}` see [String_print]
int String_printf(String *s, const char *fmt, ...) PRINTF_LIKE(2, 3);

/// like [String_printf], taking a `va_list`
int String_vprintf(String *s, const char *fmt, va_list argp) PRINTF_LIKE(2, 0);

/// [String_printf] with `{}` placeholders (see io.h): `String_print(&s, "{}:{}",
/// name, n)`. Appends to `s` and returns an `Error`; on failure (bad format,
/// out of memory) `s` is left as it was
#define String_print(s, ...) String_print_((s), io_format_args(__VA_ARGS__))
NODISCARD Error String_print_(String *s, const char *fmt, const FormatArg *args,
                              size_t nargs);

/// empties `s`, keeping its allocation
void String_reset(String *s);

/// frees `s` and leaves it empty
void String_free(String *s);

/// `free` callback for `array_free0` on an array of String
void String_free2(void *s);

/// an array of Strings
typedef array_t(String) Strings;

/// reads every line of `f` into `lines`, without the
/// trailing `\n` or `\r\n`. A final line with no newline is still included.
/// returns an error on failure, in which case `lines` is left empty
NODISCARD Error FILE_readLines(FILE *f, Strings *lines);

/// reads the whole file at `path` into `out`, replacing its contents. At most
/// `memmax` bytes are read: a bigger file fails with `EFBIG` (a `memmax` of 0
/// only accepts an empty file). Works on non-seekable files too. On failure
/// `out` is left empty. `out` must be a valid String (a zeroed one is fine)
NODISCARD Error String_readFile(const char *path, size_t memmax, String *out);

/// reads [r] to the end into `out`, replacing its contents. At most [memmax]
/// bytes are kept: more input fails with `EFBIG` (a [memmax] of 0 only accepts
/// empty input), and only one byte past the limit is read to find that out. On
/// any failure, a read error included, `out` is left empty. `out` must be a
/// valid String (a zeroed one is fine). `String_readFile` is this over a file
NODISCARD Error String_readAll(Reader r, size_t memmax, String *out);

/// removes leading and trailing whitespace from `s` in place
void String_trim(String *s);

/// splits `s` on runs of whitespace and appends each word (a new copy) to
/// `out`; leading, trailing and repeated whitespace yield no empty words. On
/// failure `out` is freed and left empty
NODISCARD Error String_split(const String *s, Strings *out);

/// splits `s` at each occurrence of the non-empty C string [delim] (an empty
/// or null [delim] is `EINVAL`) and appends each field (a new copy) to `out`.
/// Empty fields are kept: `"a,,b"` on `","` gives `"a"`, `""`, `"b"`, and `""`
/// gives one empty field. On failure `out` is freed and left empty
NODISCARD Error String_splitOn(const String *s, const char *delim, Strings *out);

/// like `String_splitOn`, but the delimiter is a String, so it may contain NUL
/// bytes: `"a\0b\0\0"` on `"\0"` gives `"a"`, `"b"`, `""`, `""`. An empty or
/// null [delim] is `EINVAL`
NODISCARD Error String_splitOnS(const String *s, const String *delim,
                                Strings *out);

/// splits `s` on runs of whitespace into exactly [nparts] words, written to
/// `parts[0..nparts)` as new copies. For when the shape is known:
/// ```
/// String kv[2];
/// etry(String_split2(&line, kv, 2));   // "name  bob" -> "name", "bob"
/// ...
/// String_free(&kv[0]); String_free(&kv[1]);
/// ```
/// `parts` are output slots: their old contents are overwritten, not freed. A
/// different number of words is `EINVAL`. On any failure every slot is left as
/// `String_empty()`, so there is nothing to free
NODISCARD Error String_split2(const String *s, String *parts, size_t nparts);

/// like `String_split2`, but splits at each occurrence of the non-empty C
/// string [delim] (an empty [delim] is `EINVAL`). Empty fields are kept:
/// `"a,,b"` on `","` is `"a"`, `""`, `"b"`, and `""` is one empty field.
/// Matches don't overlap, scanning left to right
NODISCARD Error String_splitOn2(const String *s, const char *delim, String *parts,
                      size_t nparts);

/// like `String_splitOn2`, but the delimiter is a String, so it may contain NUL
/// bytes. An empty or null [delim] is `EINVAL`
NODISCARD Error String_splitOnS2(const String *s, const String *delim,
                                 String *parts, size_t nparts);

/// true if `s` is non-empty and consists only of ASCII digits `0`-`9`
int String_isdigits(const String *s);

/// parses the decimal number in `s` to `dst`. `s` must be digits only (no
/// sign, no spaces, no trailing text, not empty). `dst` is untouched on error.
/// Fails with `EINVAL` if `s` isn't a number (or `dst` is null) and `ERANGE`
/// if it doesn't fit in a `size_t`
NODISCARD Error String_to_sizet(const String *s, size_t *dst);

/// [String_to_sizet] in base `radix` (2 to 36), see [cstr_to_sizet_ex]
NODISCARD Error String_to_sizet_ex(const String *s, size_t *dst, int radix);

/// `String_to_<name>(const String *, T *)` for each (T, name) in CSTR_TO_TYPES:
/// the same strict parsers as `cstr_to_<name>` (decimal, no whitespace, no
/// trailing text, `dst` untouched on error). A String with an embedded NUL is
/// `EINVAL`
#define STRING_DECLARE_TO_(T, N) Error String_to_##N(const String *s, T *dst);
CSTR_TO_TYPES(STRING_DECLARE_TO_)
#undef STRING_DECLARE_TO_

/// `String_to_<name>_ex(const String *, T *, int radix)` for the integer types
/// (CSTR_TO_INT_TYPES), see [cstr_to_sizet_ex]
#define STRING_DECLARE_TO_EX_(T, N)                                            \
  Error String_to_##N##_ex(const String *s, T *dst, int radix);
CSTR_TO_INT_TYPES(STRING_DECLARE_TO_EX_)
#undef STRING_DECLARE_TO_EX_

#define STRING_TO_ASSOC_(T, N) T *: String_to_##N,
/// `String_to(&s, &dst)`: like `cstr_to`, picks the parser from the type of
/// `dst`
#define String_to(s, dst)                                                      \
  _Generic((dst), CSTR_TO_TYPES(STRING_TO_ASSOC_) struct string_no_parse_ *:   \
               String_to_int)((s), (dst))

#endif // MOLKIE_STR_H

#if defined(MOLKIE_STR_IMPL) && !defined(MOLKIE_STR_IMPL_DONE)
#define MOLKIE_STR_IMPL_DONE
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

String String_empty(void) { return (String){NULL, 0, 0}; }

String String_from(const char *src, size_t n) {
  String s = String_empty();
  if (!String_extend(&s, src, n))
    String_free(&s);
  return s;
}

String String_fromc(const char *src) {
  assert(src && "src is null");
  return String_from(src, strlen(src));
}

String String_fromz(zstr z) {
  return z.p && z.len > 0 ? String_from(z.p, (size_t)z.len) : String_from("", 0);
}

zstr String_zstr(String *s) {
  if (!s || !s->buf)
    return (zstr){0, NULL};
  return (zstr){s->len > INT_MAX ? INT_MAX : (int)s->len, s->buf};
}

Error String_format(Writer w, const String *s, FormatSpec spec) {
  if (spec.type == '?')
    return cstr_debug(w, s && s->buf ? s->buf : "", s && s->buf ? s->len : 0,
                      spec);
  const char *c = String_cstr(s);
  return charptr_format(w, &c, spec);
}

const char *String_cstr(const String *s) {
  assert(s && "string is null");
  return s->buf ? s->buf : "";
}

int String_eq(const String *s, const char *other) {
  return strcmp(String_cstr(s), other) == 0;
}

int String_grow(String *s, size_t extra) {
  assert(s && "string is null");
  if (extra > SIZE_MAX - s->len - 1) { // len + extra + NUL would wrap
    errno = ENOMEM;
    return 0;
  }
  size_t need = s->len + extra + 1; // + NUL
  if (need <= s->cap)
    return 1;

  size_t cap = s->cap ? s->cap : 16;
  while (cap < need) {
    if (cap > SIZE_MAX / 2) { // doubling would wrap: take exactly what's needed
      cap = need;
      break;
    }
    cap *= 2;
  }

  char *p = realloc(s->buf, cap);
  if (!p) {
    errno = ENOMEM;
    return 0;
  }
  s->buf = p;
  s->cap = cap;
  s->buf[s->len] = 0;
  return 1;
}

int String_putc(String *s, char c) { return String_extend(s, &c, 1); }

int String_extend(String *s, const char *src, size_t n) {
  assert(s && "string is null");
  // [src] may point into [s] itself; remember where, since grow can realloc
  size_t off = SIZE_MAX;
  if (s->buf && src >= s->buf && src < s->buf + s->cap)
    off = (size_t)(src - s->buf);
  if (!String_grow(s, n)) // always, so `buf` is non-null even when n == 0
    return 0;
  if (off != SIZE_MAX)
    src = s->buf + off;
  if (n)
    memmove(s->buf + s->len, src, n);
  s->len += n;
  s->buf[s->len] = 0;
  return 1;
}

int String_puts(String *s, const char *src) {
  assert(src && "src is null");
  return String_extend(s, src, strlen(src));
}

int String_vprintf(String *s, const char *fmt, va_list argp) {
  assert(s && "string is null");
  va_list argp2;
  va_copy(argp2, argp);
  int n = vsnprintf(NULL, 0, fmt, argp2);
  va_end(argp2);
  if (n < 0)
    return 0;

  if (!String_grow(s, (size_t)n))
    return 0;

  int n1 = vsnprintf(s->buf + s->len, (size_t)n + 1, fmt, argp);
  if (n1 < 0) {
    s->buf[s->len] = 0; // drop whatever vsnprintf left behind
    return 0;
  }

  s->len += (size_t)n1;
  return 1;
}

static Error _StringAppend(void *ctx, const char *buf, size_t n) {
  if (!String_extend(ctx, buf, n))
    return enew_printf(ENOMEM, "unable to grow string by %zu bytes", n);
  return eok();
}

Error String_print_(String *s, const char *fmt, const FormatArg *args,
                    size_t nargs) {
  assert(s && "string is null");
  size_t len = s->len;
  Error e = io_format((Writer){_StringAppend, s}, fmt, args, nargs);
  if (!e.ok && s->buf) {
    s->len = len; // all or nothing
    s->buf[len] = 0;
  }
  return e;
}

int String_printf(String *s, const char *fmt, ...) {
  va_list argp;
  va_start(argp, fmt);
  int ok = String_vprintf(s, fmt, argp);
  va_end(argp);
  return ok;
}

void String_reset(String *s) {
  assert(s && "string is null");
  s->len = 0;
  if (s->buf)
    s->buf[0] = 0;
}

void String_free(String *s) {
  if (!s)
    return;
  free(s->buf);
  s->buf = NULL;
  s->len = 0;
  s->cap = 0;
}

void String_free2(void *s) { String_free(s); }

static int _isws(char c) { return isspace((unsigned char)c); }

void String_trim(String *s) {
  assert(s && "string is null");
  if (!s->buf)
    return;
  size_t start = 0, end = s->len;
  while (end > start && _isws(s->buf[end - 1]))
    end--;
  while (start < end && _isws(s->buf[start]))
    start++;
  s->len = end - start;
  memmove(s->buf, s->buf + start, s->len);
  s->buf[s->len] = 0;
}

int String_isdigits(const String *s) {
  assert(s && "string is null");
  if (s->len == 0)
    return 0;
  for (size_t i = 0; i < s->len; i++)
    if (!isdigit((unsigned char)s->buf[i]))
      return 0;
  return 1;
}

Error String_to_sizet(const String *s, size_t *dst) {
  assert(s && "string is null");
  if (!dst)
    return enew_printf(EINVAL, "dst is null");
  // String_isdigits is length-based, so an embedded NUL is rejected here
  // rather than silently ending the number
  if (!String_isdigits(s))
    return enew_printf(EINVAL, "\"%.*s\" is not a number", (int)s->len,
                String_cstr(s));
  return cstr_to_sizet(String_cstr(s), dst);
}

// the String is length-based, so an embedded NUL is rejected here rather than
// silently ending the number
#define STRING_TO_(T, N)                                                       \
  Error String_to_##N(const String *s, T *dst) {                               \
    assert(s && "string is null");                                             \
    const char *c = String_cstr(s);                                            \
    if (strlen(c) != s->len)                                                   \
      return enew_printf(EINVAL, "\"%.*s\" is not a number", (int)s->len, c);         \
    return cstr_to_##N(c, dst);                                                \
  }
CSTR_TO_TYPES(STRING_TO_)
#undef STRING_TO_

#define STRING_TO_EX_(T, N)                                                    \
  Error String_to_##N##_ex(const String *s, T *dst, int radix) {               \
    assert(s && "string is null");                                             \
    const char *c = String_cstr(s);                                            \
    if (strlen(c) != s->len)                                                   \
      return enew_printf(EINVAL, "\"%.*s\" is not a number", (int)s->len, c);  \
    return cstr_to_##N##_ex(c, dst, radix);                                    \
  }
CSTR_TO_INT_TYPES(STRING_TO_EX_)
#undef STRING_TO_EX_

Error String_to_sizet_ex(const String *s, size_t *dst, int radix) {
  assert(s && "string is null");
  const char *c = String_cstr(s);
  if (strlen(c) != s->len)
    return enew_printf(EINVAL, "\"%.*s\" is not a number", (int)s->len, c);
  return cstr_to_sizet_ex(c, dst, radix);
}

Error String_split(const String *s, Strings *out) {
  assert(s && "string is null");
  assert(out && "out is null");

  const char *p = String_cstr(s), *end = p + s->len;
  while (p < end) {
    while (p < end && _isws(*p))
      p++;
    const char *w = p;
    while (p < end && !_isws(*p))
      p++;
    if (p == w)
      break;

    String word = String_from(w, (size_t)(p - w));
    if (!word.buf) {
      array_free0(out, String_free2);
      return enew_printf(ENOMEM, "out of memory splitting string");
    }
    Error e = array_push(out, &word);
    if (!e.ok) {
      String_free(&word);
      array_free0(out, String_free2);
      return e;
    }
  }
  return eok();
}

// Iterates the fields of `s`: on runs of whitespace (dlen == 0) or on `delim`.
typedef struct {
  const char *p, *end;
  const char *delim;
  size_t dlen;
  int done;
} _SplitIter;

// next field into [*tok, *n]; 0 when there are no more
static int _splitNext(_SplitIter *it, const char **tok, size_t *n) {
  if (it->done)
    return 0;
  if (!it->dlen) {
    while (it->p < it->end && _isws(*it->p))
      it->p++;
    if (it->p == it->end)
      return it->done = 1, 0;
    *tok = it->p;
    while (it->p < it->end && !_isws(*it->p))
      it->p++;
    *n = (size_t)(it->p - *tok);
    return 1;
  }
  *tok = it->p;
  const char *q = it->p;
  while ((size_t)(it->end - q) >= it->dlen &&
         !(*q == *it->delim && !memcmp(q, it->delim, it->dlen)))
    q++;
  if ((size_t)(it->end - q) < it->dlen) { // no more delimiters: the last field
    *n = (size_t)(it->end - it->p);
    it->done = 1;
  } else {
    *n = (size_t)(q - it->p);
    it->p = q + it->dlen;
  }
  return 1;
}

// [delim] null: split on whitespace; otherwise on the [dlen] bytes at [delim]
static Error _splitFixed(const String *s, const char *delim, size_t dlen,
                         String *parts, size_t nparts) {
  if (!s)
    return enew_printf(EINVAL, "string is null");
  if (!parts && nparts)
    return enew_printf(EINVAL, "parts is null");
  if (delim && !dlen)
    return enew_printf(EINVAL, "delimiter is empty");
  for (size_t i = 0; i < nparts; i++)
    parts[i] = String_empty();

  const char *base = String_cstr(s);
  const char *tok;
  size_t n, count = 0;
  _SplitIter it = {base, base + s->len, delim, dlen, 0};
  while (_splitNext(&it, &tok, &n))
    count++;
  if (count != nparts)
    return enew_printf(EINVAL, "expected %zu parts, found %zu", nparts, count);

  it = (_SplitIter){base, base + s->len, delim, dlen, 0};
  for (size_t i = 0; _splitNext(&it, &tok, &n); i++) {
    parts[i] = String_from(tok, n);
    if (!parts[i].buf && n) { // empty fields may legitimately have no buf
      for (size_t j = 0; j < i; j++)
        String_free(&parts[j]);
      for (size_t j = 0; j < nparts; j++)
        parts[j] = String_empty();
      return enew_printf(ENOMEM, "out of memory splitting string");
    }
  }
  return eok();
}

static Error _splitOn(const String *s, const char *delim, size_t dlen,
                      Strings *out) {
  assert(out && "out is null");
  if (!s)
    return enew_printf(EINVAL, "string is null");
  if (!delim || !dlen)
    return enew_printf(EINVAL, "delimiter is null or empty");

  const char *base = String_cstr(s), *tok;
  size_t n;
  _SplitIter it = {base, base + s->len, delim, dlen, 0};
  while (_splitNext(&it, &tok, &n)) {
    String part = String_from(tok, n);
    if (!part.buf && n) {
      array_free0(out, String_free2);
      return enew_printf(ENOMEM, "out of memory splitting string");
    }
    Error e = array_push(out, &part);
    if (!e.ok) {
      String_free(&part);
      array_free0(out, String_free2);
      return e;
    }
  }
  return eok();
}

Error String_splitOn(const String *s, const char *delim, Strings *out) {
  return _splitOn(s, delim, delim ? strlen(delim) : 0, out);
}

Error String_splitOnS(const String *s, const String *delim, Strings *out) {
  if (!delim)
    return enew_printf(EINVAL, "delimiter is null or empty");
  return _splitOn(s, String_cstr(delim), delim->len, out);
}

Error String_split2(const String *s, String *parts, size_t nparts) {
  return _splitFixed(s, NULL, 0, parts, nparts);
}

Error String_splitOn2(const String *s, const char *delim, String *parts,
                      size_t nparts) {
  if (!delim)
    return enew_printf(EINVAL, "delimiter is null");
  return _splitFixed(s, delim, strlen(delim), parts, nparts);
}

Error String_splitOnS2(const String *s, const String *delim, String *parts,
                       size_t nparts) {
  if (!delim)
    return enew_printf(EINVAL, "delimiter is null");
  return _splitFixed(s, String_cstr(delim), delim->len, parts, nparts);
}

// moves `*line` into `lines`. on success `*line` is reset to empty
static Error _pushLine(Strings *lines, String *line) {
  Error e = array_push(lines, line);
  if (!e.ok)
    return e;
  *line = String_empty();
  return eok();
}

Error FILE_readLines(FILE *f, Strings *lines) {
  assert(f && "file is null");
  assert(lines && "lines is null");

  String line = String_empty();
  Error e = eok();
  int have = 0; // a line is in progress (so a last line w/o '\n' still counts)

  // byte by byte, so embedded NULs and a "\r\n" split anywhere are handled
  int c;
  while ((c = getc(f)) != EOF) {
    have = 1;
    if (c == '\n') {
      if (line.len && line.buf[line.len - 1] == '\r') {
        line.len--;
        line.buf[line.len] = 0;
      }
      if (!String_grow(&line, 0)) { // non-null buf even for an empty line
        e = enew_printf(ENOMEM, "out of memory reading line %zu", lines->len + 1);
        goto fail;
      }
      e = _pushLine(lines, &line);
      if (!e.ok)
        goto fail;
      have = 0;
    } else if (!String_putc(&line, (char)c)) {
      e = enew_printf(ENOMEM, "out of memory reading line %zu", lines->len + 1);
      goto fail;
    }
  }
  if (ferror(f)) {
    e = eerrno_printf("unable to read after line %zu", lines->len);
    goto fail;
  }

  if (have) {
    e = _pushLine(lines, &line);
    if (!e.ok)
      goto fail;
  }
  return eok();

fail:
  String_free(&line);
  array_free0(lines, String_free2);
  return e;
}

Error String_readAll(Reader r, size_t memmax, String *out) {
  if (!out)
    return enew_printf(EINVAL, "out is null");
  String_reset(out);
  if (!r.read)
    return enew_printf(EINVAL, "reader is not initialised");

  Error eret = eok();
  Error rerr = eok();
  char chunk[BUFSIZ];
  size_t nRead = 0, want;
  do {
    // ask for one byte past the limit so oversized input is noticed
    size_t room = memmax - out->len;
    want = room < sizeof chunk ? room + 1 : sizeof chunk;
    rerr = Rread(r, chunk, want, &nRead);
    // keep what arrived even if the read then failed
    if (!String_extend(out, chunk, nRead) && rerr.ok)
      rerr = enew_printf(ENOMEM, "out of memory reading input");
    if (rerr.ok && out->len > memmax)
      rerr = enew_printf(EFBIG, "input is larger than %zu bytes", memmax);
  } while (rerr.ok && nRead == want);

  if (!rerr.ok)
    String_reset(out);
  etry(rerr);
end:
  return eret;
}

Error String_readFile(const char *path, size_t memmax, String *out) {
  if (!out)
    return enew_printf(EINVAL, "out is null");
  String_reset(out);
  if (!path)
    return enew_printf(EINVAL, "path is null");

  Error eret = eok();
  FILE *f = NULL;
  etry(io_open(&f, path, "rb"));
  etry2_printf(String_readAll(FILE_reader(f), memmax, out), "reading %s", path);
end:
  if (f)
    ejoin(&eret, io_close(f)); // the read error wins over a close error
  if (!eret.ok)
    String_reset(out);
  return eret;
}

#endif // MOLKIE_STR_IMPL

// Tests: compiled where MTEST (all modules) or MOLKIE_STR_TEST (just this one)
// is defined. Needs MOLKIE_STR_IMPL,
// MOLKIE_CSTR_IMPL, MOLKIE_ARRAY_IMPL and MOLKIE_ERR_IMPL in the same program.
#if (defined(MTEST) || defined(MOLKIE_STR_TEST)) && !defined(MOLKIE_STR_TESTS)
#define MOLKIE_STR_TESTS
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "test.h"

static void str_print_braces(void) {
  String s = String_empty();
  assert(String_printf(&s, "%d|", 7));
  Error e = String_print(&s, "{}:{:>3}", "ab", 5);
  assert(e.ok);
  assert(!strcmp(s.buf, "7|ab:  5"));
  e = String_print(&s, "{} {}", 1); // bad format: s is left as it was
  assert(!e.ok);
  ASSERT_EQ(e.code, EINVAL);
  efree(&e);
  assert(s.len == 8 && !strcmp(s.buf, "7|ab:  5"));
  e = String_print(&s, "x");
  assert(e.ok && !strcmp(s.buf, "7|ab:  5x"));
  String_free(&s);
}

static void str_format(void) {
  char b[64];
  Scratch sc = Scratch_init(b, sizeof b);
  String s = String_fromc("héllo");
  String e = String_empty();
  assert(io_fprint(Scratch_writer(&sc), "[{}] [{:>7}] [{:.2}] [{}] {}", &s, &s,
                   &s, &e, 5)
             .ok);
  assert(!strcmp(b, "[héllo] [  héllo] [hé] [] 5"));
  String_free(&s);
}

static void str_fromz(void) {
  char raw[] = {'a', 0, 'b', 'X'};
  String s = String_fromz((zstr){3, raw}); // len bounds the copy, NUL kept
  assert(s.buf && s.len == 3 && !memcmp(s.buf, "a\0b", 4) && s.buf[3] == 0);
  String_free(&s);
  s = String_fromz((zstr){0, raw});
  assert(s.buf && s.len == 0 && s.buf[0] == 0);
  String_free(&s);
  s = String_fromz((zstr){4, NULL});
  assert(s.buf && s.len == 0);
  String_free(&s);
}

static void str_zstr(void) {
  String s = String_from("12;a\0b", 6);
  zstr z = String_zstr(&s), t;
  assert(z.len == 6 && z.p == s.buf);
  assert(zstrchr(&z, ';', &t).ok && t.len == 2 && t.p == s.buf);
  int v;
  assert(zstr_to_int(t, &v).ok && v == 12);
  assert(zstrchr(&z, ';', &t).ok && t.len == 3 && !memcmp(t.p, "a\0b", 3));
  String_free(&s);
  z = String_zstr(&s); // freed: buffer-less
  assert(z.len == 0 && z.p == NULL);
  z = String_zstr(NULL);
  assert(z.len == 0 && z.p == NULL);
  s = String_empty();
  z = String_zstr(&s);
  assert(z.len == 0 && z.p == NULL);
}

static void str_format_debug(void) {
#define DBG_IS(want, ...)                                                      \
  do {                                                                         \
    char b_[256];                                                              \
    Scratch s_ = Scratch_init(b_, sizeof b_);                                  \
    Error e_ = io_fprint(Scratch_writer(&s_), __VA_ARGS__);                    \
    if (!e_.ok || strcmp(b_, want)) {                                          \
      fprintf(stderr, "want \"%s\" got \"%s\"\n", want, b_);                    \
      assert(0);                                                               \
    }                                                                          \
  } while (0)
  String s = String_fromc("plain");
  DBG_IS("\"plain\"", "{:?}", &s);
  String_free(&s);
  s = String_from("zsh\0-c\0foo\0", 11); // embedded and trailing NULs
  DBG_IS("\"zsh\\0-c\\0foo\\0\"", "{:?}", &s);
  DBG_IS("zsh", "{}", &s); // plain {} still stops at the NUL
  String_free(&s);
  s = String_from("a\0\0b", 4); // consecutive NULs
  DBG_IS("\"a\\0\\0b\"", "{:?}", &s);
  String_free(&s);
  s = String_from("\n\t\r\"\\", 5);
  DBG_IS("\"\\n\\t\\r\\\"\\\\\"", "{:?}", &s);
  String_free(&s);
  s = String_from("\x01\x7f\x1f", 3);
  DBG_IS("\"\\x01\\x7f\\x1f\"", "{:?}", &s);
  String_free(&s);
  s = String_fromc("h\xC3\xA9llo"); // é passes through
  DBG_IS("\"h\xC3\xA9llo\"", "{:?}", &s);
  DBG_IS("   \"h\xC3\xA9llo\"", "{:>10?}", &s); // 7 chars with quotes, é counts once
  String_free(&s);
  s = String_from("a\xC3\xA9\xFF\xC3", 5); // invalid UTF-8 is escaped
  DBG_IS("\"a\xC3\xA9\\xff\\xc3\"", "{:?}", &s);
  String_free(&s);
  s = String_from("\xE0\x80\x80\xED\xA0\x80", 6); // overlong, surrogate
  DBG_IS("\"\\xe0\\x80\\x80\\xed\\xa0\\x80\"", "{:?}", &s);
  String_free(&s);
  s = String_empty();
  DBG_IS("\"\"", "{:?}", &s);
  DBG_IS("[\"\"   ]", "[{:5?}]", &s);
  String_free(&s);
  String nb = {0}; // no buffer
  DBG_IS("\"\"", "{:?}", &nb);
  s = String_from("a\0b", 3);
  DBG_IS("[\"a\\0b\"]", "[{:?}]", &s);
  DBG_IS("[  \"a\\0b\"]", "[{:>8?}]", &s); // 6 chars: quotes and \0 count
  DBG_IS("[\"a\\0b\"  ]", "[{:8?}]", &s);
  DBG_IS("[ \"a\\0b\" ]", "[{:^8?}]", &s);
  DBG_IS("[**\"a\\0b\"]", "[{:*>8?}]", &s);
  DBG_IS("\"a\"...", "{:.1?}", &s);
  DBG_IS("\"a\\0b\"", "{:.3?}", &s); // nothing cut: no ...
  DBG_IS("\"\"...", "{:.0?}", &s);
  DBG_IS("  \"a\"...", "{:>8.1?}", &s);
  String_free(&s);
  s = String_fromc("\xC3\xA9\xC3\xA9");
  DBG_IS("\"\xC3\xA9\"...", "{:.3?}", &s); // never splits a sequence
  String_free(&s);
  // other type chars still fail
  s = String_fromc("x");
  char b[16];
  Scratch sc = Scratch_init(b, sizeof b);
  Error e = io_fprint(Scratch_writer(&sc), "{:d}", &s);
  assert(!e.ok && e.code == EINVAL && !b[0]);
  efree(&e);
  e = io_fprint(Scratch_writer(&sc), "{:x}", &s);
  assert(!e.ok && e.code == EINVAL && !b[0]);
  efree(&e);
  DBG_IS("x", "{:s}", &s);
  String_free(&s);
#undef DBG_IS
}

static void str_eq(void) {
  String s = String_fromc("abc");
  assert(String_eq(&s, "abc"));
  assert(!String_eq(&s, "abd"));
  assert(!String_eq(&s, "ab"));
  String e = String_empty();
  assert(String_eq(&e, ""));
  String_free(&s);
}

static void str_trim(void) {
  String s = String_fromc(" \t a b \r\n");
  String_trim(&s);
  assert(String_eq(&s, "a b"));
  String_free(&s);
  String blank = String_fromc("  \n");
  String_trim(&blank);
  assert(String_eq(&blank, "") && blank.len == 0);
  String_free(&blank);
}

static void str_split(void) {
  String s = String_fromc("  one two\t\tthree \n");
  Strings w = array_empty(String);
  assert(String_split(&s, &w).ok);
  ASSERT_EQ(w.len, 3);
  assert(String_eq(&w.elements[0], "one"));
  assert(String_eq(&w.elements[1], "two"));
  assert(String_eq(&w.elements[2], "three"));
  array_free0(&w, String_free2);

  String none = String_fromc(" \t ");
  assert(String_split(&none, &w).ok);
  ASSERT_EQ(w.len, 0);
  array_free0(&w, String_free2);
  String_free(&s);
  String_free(&none);
}

static void str_split_on(void) {
  String s = String_fromc("a,,b,");
  Strings w = array_empty(String);
  assert(String_splitOn(&s, ",", &w).ok);
  ASSERT_EQ(w.len, 4);
  assert(String_eq(&w.elements[0], "a") && String_eq(&w.elements[1], "") &&
         String_eq(&w.elements[2], "b") && String_eq(&w.elements[3], ""));
  assert(String_splitOn(&s, ",", &w).ok); // appends
  ASSERT_EQ(w.len, 8);
  array_free0(&w, String_free2);

  String m = String_fromc("k=v, x=y");
  assert(String_splitOn(&m, ", ", &w).ok);
  ASSERT_EQ(w.len, 2);
  assert(String_eq(&w.elements[1], "x=y"));
  array_free0(&w, String_free2);

  String none = String_empty();
  assert(String_splitOn(&none, ",", &w).ok);
  ASSERT_EQ(w.len, 1); // one empty field
  array_free0(&w, String_free2);

  assert(String_splitOn(&s, "", &w).code == EINVAL);
  assert(String_splitOn(&s, NULL, &w).code == EINVAL);
  ASSERT_EQ(w.len, 0);
  String_free(&s);
  String_free(&m);
}

static void str_split_on_s(void) {
  // NUL-delimited, ending in a double NUL: the last two fields are empty
  String s = String_from("a\0b\0\0", 5), d = String_from("\0", 1);
  Strings w = array_empty(String);
  assert(String_splitOnS(&s, &d, &w).ok);
  assert(w.len == 4);
  assert(w.elements[0].len == 1 && w.elements[0].buf[0] == 'a');
  assert(w.elements[1].len == 1 && w.elements[1].buf[0] == 'b');
  assert(w.elements[2].len == 0 && w.elements[3].len == 0);
  array_free0(&w, String_free2);

  String m = String_from("x\0\0y\0\0", 6), dd = String_from("\0\0", 2);
  assert(String_splitOnS(&m, &dd, &w).ok);
  assert(w.len == 3 && w.elements[0].len == 1 && w.elements[1].len == 1 &&
         w.elements[2].len == 0);
  array_free0(&w, String_free2);

  String e = String_empty();
  assert(String_splitOnS(&s, &e, &w).code == EINVAL);
  assert(String_splitOnS(&s, NULL, &w).code == EINVAL);
  String p[4];
  assert(String_splitOnS2(&s, &d, p, 4).ok);
  assert(p[0].len == 1 && p[1].len == 1 && !p[2].len && !p[3].len);
  for (int i = 0; i < 4; i++)
    String_free(&p[i]);
  assert(!String_splitOnS2(&s, &d, p, 3).ok);
  assert(String_splitOnS2(&s, &e, p, 4).code == EINVAL);
  String_free(&s), String_free(&d), String_free(&m), String_free(&dd);
}

static void str_split2(void) {
  String s = String_fromc("  name \t bob\n");
  String kv[2];
  assert(String_split2(&s, kv, 2).ok);
  assert(String_eq(&kv[0], "name") && String_eq(&kv[1], "bob"));
  String_free(&kv[0]);
  String_free(&kv[1]);

  Error e = String_split2(&s, kv, 3); // wrong count: EINVAL, slots left empty
  assert(!e.ok);
  ASSERT_EQ(e.code, EINVAL);
  assert(!kv[0].buf && !kv[1].buf);
  assert(!String_split2(&s, kv, 1).ok);

  String blank = String_fromc(" \t ");
  assert(String_split2(&blank, NULL, 0).ok); // zero words, zero slots
  assert(!String_split2(&blank, kv, 1).ok);
  assert(String_split2(&s, NULL, 2).code == EINVAL);
  String_free(&s);
  String_free(&blank);
}

static void str_split_on2(void) {
  String s = String_fromc("a,,b,");
  String p[4];
  assert(String_splitOn2(&s, ",", p, 4).ok);
  assert(String_eq(&p[0], "a") && String_eq(&p[1], "") &&
         String_eq(&p[2], "b") && String_eq(&p[3], ""));
  for (int i = 0; i < 4; i++)
    String_free(&p[i]);
  assert(!String_splitOn2(&s, ",", p, 3).ok);

  String m = String_fromc("k=v, x=y");
  assert(String_splitOn2(&m, ", ", p, 2).ok); // multi-byte delimiter
  assert(String_eq(&p[0], "k=v") && String_eq(&p[1], "x=y"));
  String_free(&p[0]);
  String_free(&p[1]);

  String ov = String_fromc("aaa"); // matches don't overlap
  assert(String_splitOn2(&ov, "aa", p, 2).ok);
  assert(String_eq(&p[0], "") && String_eq(&p[1], "a"));
  String_free(&p[1]);

  String none = String_empty(); // one empty field
  assert(String_splitOn2(&none, ",", p, 1).ok);
  assert(String_eq(&p[0], ""));
  assert(!String_splitOn2(&none, ",", p, 0).ok);

  assert(String_splitOn2(&s, "", p, 1).code == EINVAL);
  assert(String_splitOn2(&s, NULL, p, 1).code == EINVAL);
  String_free(&s);
  String_free(&m);
  String_free(&ov);
}

static void str_isdigits(void) {
  String d = String_fromc("0123456789");
  assert(String_isdigits(&d));
  String m = String_fromc("12a4");
  assert(!String_isdigits(&m));
  String e = String_empty();
  assert(!String_isdigits(&e));
  String neg = String_fromc("-1");
  assert(!String_isdigits(&neg));
  String_free(&d);
  String_free(&m);
  String_free(&neg);
}

static void str_to_sizet(void) {
  size_t n = 7;
  String s = String_fromc("12345");
  assert(String_to_sizet(&s, &n).ok);
  ASSERT_EQ(n, 12345);
  String_reset(&s);
  String_puts(&s, "007");
  assert(String_to_sizet(&s, &n).ok);
  ASSERT_EQ(n, 7);
  String_reset(&s);
  String_puts(&s, "18446744073709551615"); // SIZE_MAX on 64-bit
  assert(String_to_sizet(&s, &n).ok);
  ASSERT_EQ(n, SIZE_MAX);
  String_free(&s);
}

static void str_to_radix(void) {
  String s = String_fromc("ff");
  int i;
  size_t n;
  assert(String_to_int_ex(&s, &i, 16).ok && i == 255);
  assert(String_to_sizet_ex(&s, &n, 16).ok && n == 255);
  assert(String_to_int_ex(&s, &i, 10).code == EINVAL);
  String_free(&s);
}

static void str_to_generic(void) {
  String s = String_fromc("-12");
  int i = 0;
  assert(String_to(&s, &i).ok && i == -12);
  assert(String_to_int(&s, &i).ok);
  unsigned u = 5;
  Error e = String_to(&s, &u); // unsigned takes no sign
  assert(!e.ok && e.code == EINVAL && u == 5);
  String d = String_fromc("2.5");
  double x;
  assert(String_to(&d, &x).ok && x == 2.5);
  String b = String_fromc("true");
  _Bool flag = 0;
  assert(String_to(&b, &flag).ok && flag);
  size_t n;
  String big = String_fromc("99999999999999999999999");
  assert(String_to(&big, &n).code == ERANGE);
  String sp = String_fromc(" 1");
  assert(String_to(&sp, &i).code == EINVAL);
  String nul = String_from("1\0" "2", 3); // embedded NUL
  assert(String_to(&nul, &i).code == EINVAL);
  String_free(&s);
  String_free(&d);
  String_free(&b);
  String_free(&big);
  String_free(&sp);
  String_free(&nul);
}

static void str_to_sizet_errors(void) {
  size_t n = 7;
  const char *bad[] = {"", "-1", "+1", " 1", "1 ", "12a", "1.5"};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
    String s = String_fromc(bad[i]);
    Error e = String_to_sizet(&s, &n);
    assert(!e.ok);
    ASSERT_EQ(e.code, EINVAL);
    ASSERT_EQ(n, 7); // untouched
    String_free(&s);
  }
  String empty = String_empty(); // null buf
  assert(String_to_sizet(&empty, &n).code == EINVAL);

  // an embedded NUL must not be read as the end of the number
  String nul = String_from("12\0" "34", 5);
  assert(String_to_sizet(&nul, &n).code == EINVAL);
  ASSERT_EQ(n, 7);
  String_free(&nul);

  String big = String_fromc("99999999999999999999999");
  Error e = String_to_sizet(&big, &n);
  assert(!e.ok);
  ASSERT_EQ(e.code, ERANGE);
  ASSERT_EQ(n, 7);
  String_free(&big);

  String ok = String_fromc("1");
  assert(String_to_sizet(&ok, NULL).code == EINVAL);
  String_free(&ok);
}

static Strings str_read(const char *data, size_t n, Error *e) {
  Strings lines = array_empty(String);
  FILE *f = fmemopen((void *)data, n, "r");
  assert(f);
  *e = FILE_readLines(f, &lines);
  fclose(f);
  return lines;
}

static void str_readlines(void) {
  Error e;
  Strings l = str_read("a\r\nb\n\nlast", 12, &e);
  assert(e.ok);
  ASSERT_EQ(l.len, 4);
  assert(String_eq(&l.elements[0], "a"));
  assert(String_eq(&l.elements[1], "b"));
  assert(String_eq(&l.elements[2], "") && l.elements[2].buf);
  assert(String_eq(&l.elements[3], "last"));
  array_free0(&l, String_free2);
}

static void str_readlines_nul(void) {
  Error e;
  Strings l = str_read("ab\0cd\nef\n", 9, &e);
  assert(e.ok);
  ASSERT_EQ(l.len, 2);
  ASSERT_EQ(l.elements[0].len, 5);
  assert(!memcmp(l.elements[0].buf, "ab\0cd", 5));
  assert(String_eq(&l.elements[1], "ef"));
  array_free0(&l, String_free2);
}

static void str_readlines_crlf_boundary(void) {
  enum { N = 4094 }; // "\r\n" would straddle a 4096-byte chunk
  static char data[N + 4];
  memset(data, 'x', N);
  memcpy(data + N, "\r\ny\n", 5 - 1);
  Error e;
  Strings l = str_read(data, N + 4, &e);
  assert(e.ok);
  ASSERT_EQ(l.len, 2);
  ASSERT_EQ(l.elements[0].len, N);
  assert(l.elements[0].buf[N - 1] == 'x');
  assert(String_eq(&l.elements[1], "y"));
  array_free0(&l, String_free2);
}

static void str_self_append(void) {
  String s = String_fromc("0123456789abcde"); // len 15, cap 16: next append grows
  assert(String_puts(&s, s.buf));
  assert(String_eq(&s, "0123456789abcde0123456789abcde"));
  assert(String_extend(&s, s.buf + 10, 5));
  assert(String_eq(&s, "0123456789abcde0123456789abcdeabcde"));
  String_free(&s);
}

static void str_grow_overflow(void) {
  String s = String_fromc("x");
  assert(!String_grow(&s, SIZE_MAX));
  assert(!String_extend(&s, "y", SIZE_MAX));
  assert(String_eq(&s, "x")); // unchanged
  String_free(&s);
}

// writes [n] bytes of a repeating pattern to a fresh temp file
static void str_mkfile(char *path, size_t n) {
  int fd = mkstemp(path);
  assert(fd >= 0);
  FILE *f = fdopen(fd, "w");
  assert(f);
  for (size_t i = 0; i < n; i++)
    fputc('a' + (int)(i % 26), f);
  assert(fclose(f) == 0);
}

static void str_readfile(void) {
  size_t sizes[] = {0, 1, 10, BUFSIZ - 1, BUFSIZ, BUFSIZ + 1, BUFSIZ * 3 + 17};
  for (size_t k = 0; k < sizeof sizes / sizeof *sizes; k++) {
    size_t n = sizes[k];
    char path[] = "/tmp/str_rf_XXXXXX";
    str_mkfile(path, n);
    String s = String_fromc("stale"); // contents are replaced
    Error e = String_readFile(path, n, &s); // exactly at the limit
    remove(path);
    assert(e.ok);
    ASSERT_EQ(s.len, n);
    for (size_t i = 0; i < n; i++)
      assert(s.buf[i] == 'a' + (int)(i % 26));
    assert(n == 0 || s.buf[n] == 0);
    String_free(&s);
  }
}

static void str_readfile_too_big(void) {
  size_t sizes[] = {1, BUFSIZ, BUFSIZ * 2 + 5};
  for (size_t k = 0; k < sizeof sizes / sizeof *sizes; k++) {
    char path[] = "/tmp/str_rf_XXXXXX";
    str_mkfile(path, sizes[k]);
    String s = String_fromc("stale");
    Error e = String_readFile(path, sizes[k] - 1, &s);
    remove(path);
    assert(!e.ok);
    ASSERT_EQ(e.code, EFBIG);
    efree(&e);
    assert(s.len == 0 && String_eq(&s, ""));
    String_free(&s);
  }
}

typedef struct {
  size_t calls;
} FailAfter;

// fills the first request (a short read would mean end of input), then fails
static Error str_failing_read(void *ctx, char *buf, size_t n, size_t *nRead) {
  FailAfter *f = ctx;
  if (f->calls++ == 0) {
    memset(buf, 'a', n);
    *nRead = n;
    return eok();
  }
  return enew_printf(EIO, "boom");
}

static void str_readall(void) {
  Cursor c = Cursor_init("hello", 5);
  String s = String_fromc("stale");
  assert(String_readAll(Cursor_reader(&c), 5, &s).ok); // exactly the limit
  assert(String_eq(&s, "hello"));

  c = Cursor_init("", 0);
  assert(String_readAll(Cursor_reader(&c), 0, &s).ok && s.len == 0);

  c = Cursor_init("x", 1);
  Error e = String_readAll(Cursor_reader(&c), 0, &s); // 0 takes only empty
  ASSERT_EQ(e.code, EFBIG);
  efree(&e);
  assert(s.len == 0);

  c = Cursor_init("hello!", 6);
  e = String_readAll(Cursor_reader(&c), 5, &s); // one byte over
  ASSERT_EQ(e.code, EFBIG);
  efree(&e);
  assert(s.len == 0 && String_eq(&s, ""));
  String_free(&s);
}

static void str_readall_big(void) {
  // several read chunks, and a limit that lands inside and just past one
  size_t n = BUFSIZ * 3 + 17;
  char *in = malloc(n);
  assert(in);
  for (size_t i = 0; i < n; i++)
    in[i] = (char)('a' + i % 26);
  String s = String_empty();
  Cursor c = Cursor_init(in, n);
  assert(String_readAll(Cursor_reader(&c), SIZE_MAX, &s).ok);
  assert(s.len == n && !memcmp(s.buf, in, n));
  c = Cursor_init(in, n);
  assert(String_readAll(Cursor_reader(&c), n, &s).ok && s.len == n);
  c = Cursor_init(in, n);
  Error e = String_readAll(Cursor_reader(&c), n - 1, &s);
  ASSERT_EQ(e.code, EFBIG);
  efree(&e);
  assert(s.len == 0);
  c = Cursor_init(in, n);
  e = String_readAll(Cursor_reader(&c), BUFSIZ, &s);
  ASSERT_EQ(e.code, EFBIG);
  efree(&e);
  String_free(&s);
  free(in);
}

static void str_readall_errors(void) {
  String s = String_fromc("stale");
  FailAfter f = {0};
  Error e = String_readAll((Reader){str_failing_read, &f}, SIZE_MAX, &s);
  ASSERT_EQ(e.code, EIO); // the read error, and nothing half-read is left
  efree(&e);
  assert(s.len == 0);

  Cursor c = Cursor_init("x", 1);
  e = String_readAll(Cursor_reader(&c), 10, NULL);
  ASSERT_EQ(e.code, EINVAL);
  efree(&e);
  e = String_readAll((Reader){0}, 10, &s);
  ASSERT_EQ(e.code, EINVAL);
  efree(&e);
  String_free(&s);
}

static void str_readfile_errors(void) {
  String s = String_empty();
  Error e = String_readFile("/nonexistent/x", 10, &s);
  ASSERT_EQ(e.code, ENOENT);
  efree(&e);
  e = String_readFile(NULL, 10, &s);
  ASSERT_EQ(e.code, EINVAL);
  e = String_readFile("/dev/null", 10, NULL);
  ASSERT_EQ(e.code, EINVAL);
  e = String_readFile("/tmp", 10, &s);
  ASSERT_EQ(e.code, EISDIR);
  efree(&e);
  // a stream with no end hits the limit instead of eating memory
  e = String_readFile("/dev/zero", 100000, &s);
  ASSERT_EQ(e.code, EFBIG);
  efree(&e);
  ASSERT_EQ(s.len, 0);
  String_free(&s);
}

static int str_tests(void) {
  static const TestCase tests[] = {
      T(str_readfile),
      T(str_readfile_too_big),
      T(str_readfile_errors),
      T(str_readall),
      T(str_readall_big),
      T(str_readall_errors),
      T(str_readlines),
      T(str_readlines_nul),
      T(str_readlines_crlf_boundary),
      T(str_self_append),
      T(str_grow_overflow),
      T(str_format),
      T(str_print_braces),
      T(str_fromz),
      T(str_zstr),
      T(str_format_debug),
      T(str_eq),        T(str_trim),
      T(str_split),     T(str_split2),
      T(str_split_on), T(str_split_on_s),
      T(str_split_on2), T(str_isdigits),
      T(str_to_sizet),
      T(str_to_radix),
      T(str_to_generic),  T(str_to_sizet_errors),
  };
  size_t n = sizeof tests / sizeof *tests, passed = 0;
  for (size_t i = 0; i < n; i++)
    passed += run_in_child(&tests[i]);
  printf("str: %zu/%zu passed\n", passed, n);
  return passed == n;
}

#endif // MTEST
