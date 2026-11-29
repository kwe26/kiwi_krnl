#ifndef _STDLIB_H
#define _STDLIB_H
#include <sys/cdefs.h>
#include <stddef.h>

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX     0x7fffffff
#define MB_CUR_MAX   4
#if !defined(alloca) && !defined(__TINYC__)
# define alloca __builtin_alloca
#endif

typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef struct { long long quot, rem; } lldiv_t;

__BEGIN_DECLS
/* memory (a compressed-memory-friendly allocator over sbrk/mmap) */
void  *malloc(size_t n) __malloc_like;
void  *calloc(size_t n, size_t sz) __malloc_like;
void  *realloc(void *p, size_t n);
void  *reallocarray(void *p, size_t n, size_t sz);
void   free(void *p);
void  *aligned_alloc(size_t align, size_t n) __malloc_like;
int    posix_memalign(void **out, size_t align, size_t n);
void  *memalign(size_t align, size_t n) __malloc_like;
void  *valloc(size_t n) __malloc_like;
#ifdef __TINYC__
void  *alloca(size_t n);
#endif

/* process */
void   exit(int status) __noreturn;
void   _Exit(int status) __noreturn;
void   _exit(int status) __noreturn;
void   abort(void) __noreturn;
int    atexit(void (*fn)(void));
int    at_quick_exit(void (*fn)(void));
void   quick_exit(int status) __noreturn;
int    system(const char *cmd);

/* environment (per process: Kiwi does not pass it across exec) */
extern char **environ;
char  *getenv(const char *name);
int    setenv(const char *name, const char *value, int overwrite);
int    unsetenv(const char *name);
int    putenv(char *string);
int    clearenv(void);

/* numbers */
int    atoi(const char *s);
long   atol(const char *s);
long long atoll(const char *s);
double atof(const char *s);
long   strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
long long strtoll(const char *s, char **end, int base);
unsigned long long strtoull(const char *s, char **end, int base);
double strtod(const char *s, char **end);
float  strtof(const char *s, char **end);
long double strtold(const char *s, char **end);
int    abs(int x);
long   labs(long x);
long long llabs(long long x);
div_t  div(int a, int b);
ldiv_t ldiv(long a, long b);
lldiv_t lldiv(long long a, long long b);

/* random numbers */
int    rand(void);
void   srand(unsigned seed);
int    rand_r(unsigned *seed);
long   random(void);
void   srandom(unsigned seed);
double drand48(void);
void   srand48(long seed);
long   lrand48(void);

/* sorting and searching */
void   qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *));
void  *bsearch(const void *key, const void *base, size_t n, size_t sz,
               int (*cmp)(const void *, const void *));

/* files and paths */
char  *realpath(const char *path, char *resolved);
int    mkstemp(char *tmpl);
int    mkstemps(char *tmpl, int suffixlen);
char  *mkdtemp(char *tmpl);
char  *mktemp(char *tmpl);

/* multibyte (UTF-8) */
int    mblen(const char *s, size_t n);
int    mbtowc(wchar_t *wc, const char *s, size_t n);
int    wctomb(char *s, wchar_t wc);
size_t mbstowcs(wchar_t *dst, const char *src, size_t n);
size_t wcstombs(char *dst, const wchar_t *src, size_t n);
__END_DECLS
#endif
