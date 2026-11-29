/* ctype.h, wctype.h, wchar.h: character classes, wide strings, UTF-8. */
#include <ctype.h>
#include <wctype.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>

#undef isdigit
#undef isupper
#undef islower
#undef isalpha
#undef isprint
#undef isgraph
#undef isascii
#undef toascii

int isdigit(int c)  { return (unsigned)c - '0' < 10; }
int isupper(int c)  { return (unsigned)c - 'A' < 26; }
int islower(int c)  { return (unsigned)c - 'a' < 26; }
int isalpha(int c)  { return ((unsigned)c | 32) - 'a' < 26; }
int isalnum(int c)  { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || ((unsigned)c | 32) - 'a' < 6; }
int isspace(int c)  { return c == ' ' || (unsigned)c - '\t' < 5; }
int isblank(int c)  { return c == ' ' || c == '\t'; }
int isprint(int c)  { return (unsigned)c - 0x20 < 0x5f; }
int isgraph(int c)  { return (unsigned)c - 0x21 < 0x5e; }
int iscntrl(int c)  { return (unsigned)c < 0x20 || c == 0x7f; }
int ispunct(int c)  { return isgraph(c) && !isalnum(c); }
int isascii(int c)  { return !(c & ~0x7f); }
int toascii(int c)  { return c & 0x7f; }
int tolower(int c)  { return isupper(c) ? c | 32 : c; }
int toupper(int c)  { return islower(c) ? c & ~32 : c; }

/* ---- wide classes: ASCII rules, everything above Latin-1 printable ---- */
int iswalpha(wint_t c)  { return c < 128 ? isalpha((int)c) : c >= 0xC0 && c != 0xD7 && c != 0xF7; }
int iswdigit(wint_t c)  { return c - '0' < 10; }
int iswalnum(wint_t c)  { return iswalpha(c) || iswdigit(c); }
int iswblank(wint_t c)  { return c == ' ' || c == '\t' || c == 0x3000; }
int iswcntrl(wint_t c)  { return c < 0x20 || (c >= 0x7f && c < 0xa0); }
int iswspace(wint_t c)  { return c < 128 ? isspace((int)c) : c == 0x85 || c == 0xa0 || c == 0x2028 || c == 0x2029 || c == 0x3000; }
int iswprint(wint_t c)  { return c < 128 ? isprint((int)c) : c >= 0xa0 && c < 0x110000; }
int iswgraph(wint_t c)  { return iswprint(c) && !iswspace(c); }
int iswpunct(wint_t c)  { return c < 128 ? ispunct((int)c) : 0; }
int iswxdigit(wint_t c) { return c < 128 && isxdigit((int)c); }
int iswlower(wint_t c)  { return c < 128 ? islower((int)c) : c >= 0xDF && c <= 0xFF && c != 0xF7; }
int iswupper(wint_t c)  { return c < 128 ? isupper((int)c) : c >= 0xC0 && c <= 0xDE && c != 0xD7; }
wint_t towlower(wint_t c) { return iswupper(c) ? c + 32 : c; }
wint_t towupper(wint_t c) { return iswlower(c) && c != 0xDF ? c - 32 : c; }

static const char *const wctype_names[] = {
    "alnum", "alpha", "blank", "cntrl", "digit", "graph",
    "lower", "print", "punct", "space", "upper", "xdigit",
};
wctype_t wctype(const char *name)
{
    for (int i = 0; i < 12; i++)
        if (strcmp(name, wctype_names[i]) == 0)
            return i + 1;
    return 0;
}
int iswctype(wint_t c, wctype_t t)
{
    static int (*const fn[])(wint_t) = {
        iswalnum, iswalpha, iswblank, iswcntrl, iswdigit, iswgraph,
        iswlower, iswprint, iswpunct, iswspace, iswupper, iswxdigit,
    };
    return t >= 1 && t <= 12 ? fn[t - 1](c) : 0;
}

/* ---- UTF-8 ---- */
size_t mbrtowc(wchar_t *wc, const char *s, size_t n, mbstate_t *ps)
{
    (void)ps;
    if (!s)
        return 0;
    if (!n)
        return (size_t)-2;
    const unsigned char *u = (const unsigned char *)s;
    unsigned c = u[0], need, v;
    if (c < 0x80) { if (wc) *wc = (wchar_t)c; return c ? 1 : 0; }
    if (c >= 0xC2 && c < 0xE0) { need = 1; v = c & 0x1F; }
    else if (c >= 0xE0 && c < 0xF0) { need = 2; v = c & 0x0F; }
    else if (c >= 0xF0 && c < 0xF5) { need = 3; v = c & 0x07; }
    else { errno = EILSEQ; return (size_t)-1; }
    if (n < need + 1)
        return (size_t)-2;
    for (unsigned i = 1; i <= need; i++) {
        if ((u[i] & 0xC0) != 0x80) { errno = EILSEQ; return (size_t)-1; }
        v = v << 6 | (u[i] & 0x3F);
    }
    if (wc) *wc = (wchar_t)v;
    return need + 1;
}

size_t wcrtomb(char *s, wchar_t wc, mbstate_t *ps)
{
    (void)ps;
    char tmp[4];
    if (!s) s = tmp;
    unsigned c = (unsigned)wc;
    if (c < 0x80) { s[0] = (char)c; return 1; }
    if (c < 0x800) { s[0] = (char)(0xC0 | c >> 6); s[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000) {
        s[0] = (char)(0xE0 | c >> 12); s[1] = (char)(0x80 | (c >> 6 & 0x3F));
        s[2] = (char)(0x80 | (c & 0x3F)); return 3;
    }
    if (c < 0x110000) {
        s[0] = (char)(0xF0 | c >> 18); s[1] = (char)(0x80 | (c >> 12 & 0x3F));
        s[2] = (char)(0x80 | (c >> 6 & 0x3F)); s[3] = (char)(0x80 | (c & 0x3F)); return 4;
    }
    errno = EILSEQ;
    return (size_t)-1;
}

int    mbsinit(const mbstate_t *ps) { (void)ps; return 1; }
size_t mbrlen(const char *s, size_t n, mbstate_t *ps) { return mbrtowc(0, s, n, ps); }
int    mblen(const char *s, size_t n) { size_t r = mbrtowc(0, s, n, 0); return r > 4 ? -1 : (int)r; }
int    mbtowc(wchar_t *wc, const char *s, size_t n) { size_t r = mbrtowc(wc, s, n, 0); return r > 4 ? -1 : (int)r; }
int    wctomb(char *s, wchar_t wc) { return s ? (int)wcrtomb(s, wc, 0) : 0; }
wint_t btowc(int c) { return c >= 0 && c < 128 ? (wint_t)c : WEOF; }
int    wctob(wint_t c) { return c < 128 ? (int)c : EOF; }

size_t mbsrtowcs(wchar_t *d, const char **s, size_t n, mbstate_t *ps)
{
    size_t i = 0;
    const char *p = *s;
    while (!d || i < n) {
        wchar_t c;
        size_t r = mbrtowc(&c, p, 4, ps);
        if (r == (size_t)-1 || r == (size_t)-2)
            return (size_t)-1;
        if (d) d[i] = c;
        if (!c) { if (d) *s = 0; return i; }
        p += r;
        i++;
    }
    *s = p;
    return i;
}

size_t wcsrtombs(char *d, const wchar_t **s, size_t n, mbstate_t *ps)
{
    size_t o = 0;
    const wchar_t *p = *s;
    for (;; p++) {
        char tmp[4];
        size_t r = wcrtomb(tmp, *p, ps);
        if (r == (size_t)-1)
            return r;
        if (d && o + r > n)
            break;
        if (d) memcpy(d + o, tmp, r);
        if (!*p) { if (d) *s = 0; return o; }
        o += r;
    }
    *s = p;
    return o;
}

size_t mbstowcs(wchar_t *d, const char *s, size_t n) { return mbsrtowcs(d, &s, n, 0); }
size_t wcstombs(char *d, const wchar_t *s, size_t n) { return wcsrtombs(d, &s, n, 0); }

/* ---- wide strings ---- */
size_t wcslen(const wchar_t *s) { size_t n = 0; while (s[n]) n++; return n; }
wchar_t *wcscpy(wchar_t *d, const wchar_t *s) { wchar_t *r = d; while ((*d++ = *s++)) ; return r; }
wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}
wchar_t *wcscat(wchar_t *d, const wchar_t *s) { wcscpy(d + wcslen(d), s); return d; }
int wcscmp(const wchar_t *a, const wchar_t *b)
{
    while (*a && *a == *b) a++, b++;
    return *a < *b ? -1 : *a > *b;
}
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b || !*a)
            return *a < *b ? -1 : *a > *b;
    return 0;
}
wchar_t *wcschr(const wchar_t *s, wchar_t c)
{
    for (;; s++) { if (*s == c) return (wchar_t *)s; if (!*s) return 0; }
}
wchar_t *wcsrchr(const wchar_t *s, wchar_t c)
{
    const wchar_t *r = 0;
    for (;; s++) { if (*s == c) r = s; if (!*s) return (wchar_t *)r; }
}
wchar_t *wcsstr(const wchar_t *h, const wchar_t *n)
{
    size_t l = wcslen(n);
    for (; *h; h++)
        if (wcsncmp(h, n, l) == 0)
            return (wchar_t *)h;
    return l ? 0 : (wchar_t *)h;
}
wchar_t *wcsdup(const wchar_t *s)
{
    size_t n = (wcslen(s) + 1) * sizeof *s;
    wchar_t *d = malloc(n);
    return d ? memcpy(d, s, n) : 0;
}
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n) { return memcpy(d, s, n * sizeof *d); }
wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n) { return memmove(d, s, n * sizeof *d); }
wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) d[i] = c; return d; }
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n)
{
    for (size_t i = 0; i < n; i++) if (s[i] == c) return (wchar_t *)s + i;
    return 0;
}

static char *narrow(const wchar_t *s, size_t *map_len)
{
    size_t n = wcslen(s);
    char *b = malloc(n + 1);
    if (!b) return 0;
    for (size_t i = 0; i <= n; i++)
        b[i] = s[i] < 128 ? (char)s[i] : '?';
    *map_len = n;
    return b;
}
long wcstol(const wchar_t *s, wchar_t **end, int base)
{
    size_t n; char *e, *b = narrow(s, &n);
    long v = b ? strtol(b, &e, base) : 0;
    if (end) *end = (wchar_t *)s + (b ? e - b : 0);
    free(b);
    return v;
}
unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base)
{
    size_t n; char *e, *b = narrow(s, &n);
    unsigned long v = b ? strtoul(b, &e, base) : 0;
    if (end) *end = (wchar_t *)s + (b ? e - b : 0);
    free(b);
    return v;
}
double wcstod(const wchar_t *s, wchar_t **end)
{
    size_t n; char *e, *b = narrow(s, &n);
    double v = b ? strtod(b, &e) : 0;
    if (end) *end = (wchar_t *)s + (b ? e - b : 0);
    free(b);
    return v;
}

/* terminal width: combining marks 0, East Asian wide 2, others 1 */
int wcwidth(wchar_t c)
{
    unsigned u = (unsigned)c;
    if (!u) return 0;
    if (u < 32 || (u >= 0x7f && u < 0xa0)) return -1;
    if ((u >= 0x300 && u < 0x370) || (u >= 0x200B && u <= 0x200F)) return 0;
    if ((u >= 0x1100 && u <= 0x115F) || (u >= 0x2E80 && u <= 0xA4CF) ||
        (u >= 0xAC00 && u <= 0xD7A3) || (u >= 0xF900 && u <= 0xFAFF) ||
        (u >= 0xFE30 && u <= 0xFE4F) || (u >= 0xFF00 && u <= 0xFF60) ||
        (u >= 0xFFE0 && u <= 0xFFE6) || (u >= 0x1F300 && u <= 0x1FAFF) ||
        (u >= 0x20000 && u <= 0x3FFFD))
        return 2;
    return 1;
}
int wcswidth(const wchar_t *s, size_t n)
{
    int w = 0;
    for (size_t i = 0; i < n && s[i]; i++) {
        int c = wcwidth(s[i]);
        if (c < 0) return -1;
        w += c;
    }
    return w;
}
