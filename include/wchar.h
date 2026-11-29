#ifndef _WCHAR_H
#define _WCHAR_H
#include <sys/cdefs.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
/* Wide characters are UTF-32 code points; the multibyte encoding is UTF-8. */
typedef unsigned int wint_t;
typedef struct { unsigned int __state, __count; } mbstate_t;
#define WEOF ((wint_t)-1)
#ifndef WCHAR_MIN
# define WCHAR_MIN INT32_MIN
# define WCHAR_MAX INT32_MAX
#endif
typedef struct _kiwi_file FILE;
__BEGIN_DECLS
size_t   wcslen(const wchar_t *s);
wchar_t *wcscpy(wchar_t *d, const wchar_t *s);
wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wcscat(wchar_t *d, const wchar_t *s);
int      wcscmp(const wchar_t *a, const wchar_t *b);
int      wcsncmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wcschr(const wchar_t *s, wchar_t c);
wchar_t *wcsrchr(const wchar_t *s, wchar_t c);
wchar_t *wcsstr(const wchar_t *h, const wchar_t *n);
wchar_t *wcsdup(const wchar_t *s);
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n);
int      wmemcmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n);
long     wcstol(const wchar_t *s, wchar_t **end, int base);
unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base);
double   wcstod(const wchar_t *s, wchar_t **end);
int      wcwidth(wchar_t c);
int      wcswidth(const wchar_t *s, size_t n);
wint_t   btowc(int c);
int      wctob(wint_t c);
int      mbsinit(const mbstate_t *ps);
size_t   mbrlen(const char *s, size_t n, mbstate_t *ps);
size_t   mbrtowc(wchar_t *wc, const char *s, size_t n, mbstate_t *ps);
size_t   wcrtomb(char *s, wchar_t wc, mbstate_t *ps);
size_t   mbsrtowcs(wchar_t *d, const char **s, size_t n, mbstate_t *ps);
size_t   wcsrtombs(char *d, const wchar_t **s, size_t n, mbstate_t *ps);
wint_t   fgetwc(FILE *f);
wint_t   fputwc(wchar_t c, FILE *f);
wint_t   getwchar(void);
wint_t   putwchar(wchar_t c);
int      fputws(const wchar_t *s, FILE *f);
__END_DECLS
#endif
