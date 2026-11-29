/* stdlib.h: malloc on sbrk (shared allocator), conversions, qsort, exit. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <malloc.h>
#include <assert.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <inttypes.h>
#include <kiwi/kiwi.h>
#include "alloc.h"

static struct aheap heap;
static int heap_ready;

static void *morecore(struct aheap *h, size_t incr)
{
    incr = (incr + 65535) & ~(size_t)65535;     /* grow in 64KB steps */
    void *p = sbrk((intptr_t)incr);
    if (p == (void *)-1)
        return 0;
    if ((char *)p != h->end)
        return 0;                               /* someone else moved brk */
    h->end += incr;
    return p;
}

static void heap_init(void)
{
    void *start = sbrk(65536);
    if (start == (void *)-1) {
        write(2, "malloc: no heap\n", 16);
        _exit(127);
    }
    aheap_init(&heap, start, 65536, morecore);
    heap_ready = 1;
}

void *malloc(size_t n)
{
    if (!heap_ready)
        heap_init();
    void *p = aheap_alloc(&heap, n);
    if (!p)
        errno = ENOMEM;
    return p;
}

void free(void *p)
{
    if (p)
        aheap_free(&heap, p);
}

void *calloc(size_t n, size_t sz)
{
    if (sz && n > (size_t)-1 / sz)
        return 0;
    void *p = malloc(n * sz);
    if (p)
        memset(p, 0, n * sz);
    return p;
}

void *realloc(void *p, size_t n)
{
    if (!heap_ready)
        heap_init();
    return aheap_realloc(&heap, p, n);
}

void *memalign(size_t align, size_t n)
{
    if (!heap_ready)
        heap_init();
    void *p = aheap_memalign(&heap, align, n);
    if (!p)
        errno = ENOMEM;
    return p;
}

size_t malloc_usable_size(void *p)
{
    return p ? aheap_usable(p) : 0;
}

/* ---- process ---- */
static void (*atexit_fns[32])(void);
static int natexit;

int atexit(void (*fn)(void))
{
    if (natexit >= 32)
        return -1;
    atexit_fns[natexit++] = fn;
    return 0;
}

void __stdio_exit(void);

/* C++ and __attribute__((constructor/destructor)) support: the linker
   (ld via lib/user.ld, or tcc) collects these arrays */
typedef void (*initfn)(void);
extern initfn __preinit_array_start[] __attribute__((weak));
extern initfn __preinit_array_end[] __attribute__((weak));
extern initfn __init_array_start[] __attribute__((weak));
extern initfn __init_array_end[] __attribute__((weak));
extern initfn __fini_array_start[] __attribute__((weak));
extern initfn __fini_array_end[] __attribute__((weak));

static void run_array(initfn *a, initfn *e, int reverse)
{
    if (!a || !e)
        return;
    if (reverse)
        while (e > a) (*--e)();
    else
        for (; a < e; a++) (*a)();
}

void exit(int status)
{
    while (natexit > 0)
        atexit_fns[--natexit]();
    run_array(__fini_array_start, __fini_array_end, 1);
    __stdio_exit();
    _exit(status);
}

void _Exit(int status) { _exit(status); }

static void (*quick_fns[8])(void);
static int nquick;
int at_quick_exit(void (*fn)(void))
{
    if (nquick >= 8)
        return -1;
    quick_fns[nquick++] = fn;
    return 0;
}
void quick_exit(int status)
{
    while (nquick > 0)
        quick_fns[--nquick]();
    _exit(status);
}

void abort(void)
{
    raise(6);           /* SIGABRT: runs a handler if one is installed */
    fflush(stdout);
    write(2, "Aborted\n", 8);
    _exit(134);
}

void __kiwi_assert_fail(const char *expr, const char *file, int line, const char *fn)
{
    fprintf(stderr, "assertion failed: %s (%s:%d %s)\n", expr, file, line, fn);
    abort();
}

int main(int argc, char **argv, char **envp);

char **environ;
char *program_invocation_name = "", *program_invocation_short_name = "";

void __libc_main(int argc, char **argv, char **envp)
{
    static char *empty_env[1];
    environ = envp && *envp ? envp : empty_env;
    if (argc > 0 && argv[0]) {
        program_invocation_name = argv[0];
        char *s = strrchr(argv[0], '/');
        program_invocation_short_name = s ? s + 1 : argv[0];
    }
    run_array(__preinit_array_start, __preinit_array_end, 0);
    run_array(__init_array_start, __init_array_end, 0);
    exit(main(argc, argv, environ));
}

/* ---- numbers ---- */
int abs(int x) { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }
long long llabs(long long x) { return x < 0 ? -x : x; }

unsigned long long strtoull(const char *s, char **end, int base)
{
    const char *p = s;
    while (isspace((unsigned char)*p))
        p++;
    int neg = 0;
    if (*p == '+' || *p == '-')
        neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] | 32) == 'x' && isxdigit((unsigned char)p[2])) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = *p == '0' ? 8 : 10;
    }
    unsigned long long v = 0;
    const char *start = p;
    for (;; p++) {
        int c = (unsigned char)*p, d;
        if (isdigit(c)) d = c - '0';
        else if (isalpha(c)) d = (c | 32) - 'a' + 10;
        else break;
        if (d >= base)
            break;
        v = v * (unsigned)base + (unsigned)d;
    }
    if (end)
        *end = (char *)(p == start ? s : p);
    return neg ? -v : v;
}

long long strtoll(const char *s, char **end, int base)
{
    return (long long)strtoull(s, end, base);
}

unsigned long strtoul(const char *s, char **end, int base)
{
    return (unsigned long)strtoull(s, end, base);
}

long strtol(const char *s, char **end, int base)
{
    long long v = strtoll(s, end, base);
    if (v > LONG_MAX) { errno = ERANGE; return LONG_MAX; }
    if (v < LONG_MIN) { errno = ERANGE; return LONG_MIN; }
    return (long)v;
}

int atoi(const char *s) { return (int)strtol(s, 0, 10); }
long atol(const char *s) { return strtol(s, 0, 10); }

double strtod(const char *s, char **end)
{
    const char *p = s;
    while (isspace((unsigned char)*p))
        p++;
    int neg = 0;
    if (*p == '+' || *p == '-')
        neg = *p++ == '-';
    if (strncasecmp(p, "inf", 3) == 0) {
        p += strncasecmp(p, "infinity", 8) == 0 ? 8 : 3;
        if (end) *end = (char *)p;
        return neg ? -__builtin_inf() : __builtin_inf();
    }
    if (strncasecmp(p, "nan", 3) == 0) {
        if (end) *end = (char *)(p + 3);
        return __builtin_nan("");
    }
    long double v = 0;
    int digits = 0, ex = 0;
    while (isdigit((unsigned char)*p)) {
        v = v * 10 + (*p++ - '0');
        digits++;
    }
    if (*p == '.') {
        p++;
        while (isdigit((unsigned char)*p)) {
            v = v * 10 + (*p++ - '0');
            ex--;
            digits++;
        }
    }
    if (!digits) {
        if (end) *end = (char *)s;
        return 0;
    }
    if ((*p | 32) == 'e') {
        const char *q = p + 1;
        int eneg = 0, e = 0;
        if (*q == '+' || *q == '-')
            eneg = *q++ == '-';
        if (isdigit((unsigned char)*q)) {
            while (isdigit((unsigned char)*q))
                e = e * 10 + (*q++ - '0');
            ex += eneg ? -e : e;
            p = q;
        }
    }
    long double scale = 1, b = 10;
    int ae = ex < 0 ? -ex : ex;
    while (ae) {
        if (ae & 1) scale *= b;
        b *= b;
        ae >>= 1;
    }
    v = ex < 0 ? v / scale : v * scale;
    if (end)
        *end = (char *)p;
    return neg ? -(double)v : (double)v;
}

double atof(const char *s) { return strtod(s, 0); }

static unsigned long rand_state = 1;
int rand(void)
{
    rand_state = rand_state * 1103515245u + 12345u;
    return (int)((rand_state >> 1) & RAND_MAX);
}
void srand(unsigned seed) { rand_state = seed; }

/* ---- sorting ---- */
static void swap(char *a, char *b, size_t sz)
{
    while (sz--) {
        char t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *))
{
    char *b = base;
    while (n > 1) {
        if (n < 8) {        /* insertion sort */
            for (size_t i = 1; i < n; i++)
                for (size_t j = i; j > 0 && cmp(b + (j - 1) * sz, b + j * sz) > 0; j--)
                    swap(b + (j - 1) * sz, b + j * sz, sz);
            return;
        }
        swap(b, b + (n / 2) * sz, sz);
        size_t lo = 1, hi = n - 1;
        for (;;) {
            while (lo <= hi && cmp(b + lo * sz, b) < 0) lo++;
            while (hi >= lo && cmp(b + hi * sz, b) > 0) hi--;
            if (lo >= hi) break;
            swap(b + lo * sz, b + hi * sz, sz);
            lo++;
            hi--;
        }
        swap(b, b + hi * sz, sz);
        /* recurse on the smaller half */
        if (hi < n - hi - 1) {
            qsort(b, hi, sz, cmp);
            b += (hi + 1) * sz;
            n -= hi + 1;
        } else {
            qsort(b + (hi + 1) * sz, n - hi - 1, sz, cmp);
            n = hi;
        }
    }
}

void *bsearch(const void *key, const void *base, size_t n, size_t sz,
              int (*cmp)(const void *, const void *))
{
    const char *b = base;
    while (n) {
        const char *m = b + (n / 2) * sz;
        int c = cmp(key, m);
        if (c == 0)
            return (void *)m;
        if (c > 0) {
            b = m + sz;
            n -= n / 2 + 1;
        } else {
            n /= 2;
        }
    }
    return 0;
}

/* ---- environment (lives in this process only: exec does not pass it) ---- */
static int env_owned;          /* environ is our malloc'd copy */
static int env_count(void)
{
    int n = 0;
    while (environ && environ[n])
        n++;
    return n;
}

static int env_find(const char *name, size_t len)
{
    for (int i = 0; environ && environ[i]; i++)
        if (strncmp(environ[i], name, len) == 0 && environ[i][len] == '=')
            return i;
    return -1;
}

char *getenv(const char *name)
{
    int i = env_find(name, strlen(name));
    return i < 0 ? 0 : environ[i] + strlen(name) + 1;
}

static int env_put(char *entry, size_t namelen)
{
    int i = env_find(entry, namelen);
    if (i >= 0) {
        environ[i] = entry;
        return 0;
    }
    int n = env_count();
    char **e = malloc((size_t)(n + 2) * sizeof *e);
    if (!e)
        return -1;
    if (n)
        memcpy(e, environ, (size_t)n * sizeof *e);
    e[n] = entry;
    e[n + 1] = 0;
    if (env_owned)
        free(environ);
    environ = e;
    env_owned = 1;
    return 0;
}

int setenv(const char *name, const char *value, int overwrite)
{
    size_t nl = strlen(name);
    if (!nl || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    if (!overwrite && getenv(name))
        return 0;
    char *entry = malloc(nl + strlen(value) + 2);
    if (!entry) {
        errno = ENOMEM;
        return -1;
    }
    strcpy(entry, name);
    entry[nl] = '=';
    strcpy(entry + nl + 1, value);
    return env_put(entry, nl);
}

int putenv(char *string)
{
    char *eq = strchr(string, '=');
    if (!eq)
        return unsetenv(string);
    return env_put(string, (size_t)(eq - string));
}

int unsetenv(const char *name)
{
    size_t nl = strlen(name);
    int i;
    while ((i = env_find(name, nl)) >= 0)
        for (; environ[i]; i++)
            environ[i] = environ[i + 1];
    return 0;
}

int clearenv(void)
{
    static char *empty[1];
    if (env_owned)
        free(environ);
    env_owned = 0;
    environ = empty;
    return 0;
}

/* system(): run through kbash */
int system(const char *cmd)
{
    if (!cmd)
        return access("/bin/kbash", X_OK) == 0;
    char *argv[] = { "kbash", "-c", (char *)cmd, 0 };
    struct kiwi_spawn sp = { "/bin/kbash", argv, -1, -1, -1, 0 };
    fflush(0);
    pid_t pid = kiwi_spawn(&sp);
    if (pid < 0)
        return -1;
    int st;
    if (waitpid(pid, &st, 0) < 0)
        return -1;
    return st;
}

/* ---- numbers ---- */
long long atoll(const char *s) { return strtoll(s, 0, 10); }
float strtof(const char *s, char **end) { return (float)strtod(s, end); }
long double strtold(const char *s, char **end) { return strtod(s, end); }
div_t div(int a, int b) { div_t r = { a / b, a % b }; return r; }
ldiv_t ldiv(long a, long b) { ldiv_t r = { a / b, a % b }; return r; }
lldiv_t lldiv(long long a, long long b) { lldiv_t r = { a / b, a % b }; return r; }
intmax_t imaxabs(intmax_t x) { return x < 0 ? -x : x; }
imaxdiv_t imaxdiv(intmax_t a, intmax_t b) { imaxdiv_t r = { a / b, a % b }; return r; }
intmax_t strtoimax(const char *s, char **end, int base) { return strtoll(s, end, base); }
uintmax_t strtoumax(const char *s, char **end, int base) { return strtoull(s, end, base); }

/* ---- more random numbers ---- */
int rand_r(unsigned *seed)
{
    *seed = *seed * 1103515245u + 12345u;
    return (int)((*seed >> 1) & RAND_MAX);
}
static uint64_t r48 = 0x1234ABCD330EULL;
static uint32_t next48(void)
{
    r48 = (r48 * 0x5DEECE66DULL + 0xB) & 0xFFFFFFFFFFFFULL;
    return (uint32_t)(r48 >> 16);
}
long   random(void) { return (long)(next48() >> 1); }
void   srandom(unsigned seed) { r48 = (uint64_t)seed << 16 | 0x330E; }
long   lrand48(void) { return (long)(next48() >> 1); }
void   srand48(long seed) { srandom((unsigned)seed); }
double drand48(void) { return next48() / 4294967296.0; }

/* ---- aligned allocation (over-allocate, keep the real pointer before) ---- */
void *reallocarray(void *p, size_t n, size_t sz)
{
    if (sz && n > SIZE_MAX / sz) {
        errno = ENOMEM;
        return 0;
    }
    return realloc(p, n * sz);
}

int posix_memalign(void **out, size_t align, size_t n)
{
    if (align < sizeof(void *) || (align & (align - 1)))
        return EINVAL;
    void *p = memalign(align, n);
    if (!p)
        return ENOMEM;
    *out = p;
    return 0;
}

void *aligned_alloc(size_t align, size_t n) { return memalign(align, n); }
void *valloc(size_t n) { return memalign(4096, n); }

/* ---- paths and temporary files ---- */
char *realpath(const char *path, char *resolved)
{
    char cwd[PATH_MAX], buf[PATH_MAX * 2];
    struct stat st;
    if (stat(path, &st) < 0)
        return 0;
    if (path[0] == '/') {
        strlcpy(buf, path, sizeof buf);
    } else {
        if (!getcwd(cwd, sizeof cwd))
            return 0;
        snprintf(buf, sizeof buf, "%s/%s", cwd, path);
    }
    /* normalize: drop "." and empty parts, resolve ".." */
    char out[PATH_MAX];
    size_t ol = 0;
    char *save, *part = strtok_r(buf, "/", &save);
    out[0] = 0;
    for (; part; part = strtok_r(0, "/", &save)) {
        if (!strcmp(part, "."))
            continue;
        if (!strcmp(part, "..")) {
            while (ol > 0 && out[ol - 1] != '/')
                ol--;
            if (ol > 0)
                ol--;
            out[ol] = 0;
            continue;
        }
        if (ol + strlen(part) + 2 > sizeof out) {
            errno = ENAMETOOLONG;
            return 0;
        }
        out[ol++] = '/';
        strcpy(out + ol, part);
        ol += strlen(part);
    }
    if (!ol)
        strcpy(out, "/");
    if (!resolved && !(resolved = malloc(PATH_MAX)))
        return 0;
    strlcpy(resolved, out, PATH_MAX);
    return resolved;
}

static int fill_template(char *tmpl, int suffixlen)
{
    size_t l = strlen(tmpl);
    if (l < 6 + (size_t)suffixlen || memcmp(tmpl + l - suffixlen - 6, "XXXXXX", 6)) {
        errno = EINVAL;
        return -1;
    }
    static unsigned counter;
    unsigned v = (unsigned)getpid() * 2654435761u ^ kiwi_uptime_ms() ^ (counter++ * 40503u);
    static const char chars[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    for (int i = 0; i < 6; i++) {
        tmpl[l - suffixlen - 6 + i] = chars[v % 36];
        v = v / 36 + (v << 7) + (unsigned)i;
    }
    return 0;
}

int mkstemps(char *tmpl, int suffixlen)
{
    for (int tries = 0; tries < 100; tries++) {
        if (fill_template(tmpl, suffixlen) < 0)
            return -1;
        int fd = open(tmpl, O_RDWR | O_CREAT | O_EXCL);
        if (fd >= 0 || errno != EEXIST)
            return fd;
    }
    errno = EEXIST;
    return -1;
}
int mkstemp(char *tmpl) { return mkstemps(tmpl, 0); }

char *mkdtemp(char *tmpl)
{
    for (int tries = 0; tries < 100; tries++) {
        if (fill_template(tmpl, 0) < 0)
            return 0;
        if (mkdir(tmpl, 0700) == 0)
            return tmpl;
        if (errno != EEXIST)
            return 0;
    }
    return 0;
}

char *mktemp(char *tmpl)
{
    struct stat st;
    for (int tries = 0; tries < 100; tries++) {
        if (fill_template(tmpl, 0) < 0)
            return tmpl;
        if (stat(tmpl, &st) < 0)
            return tmpl;
    }
    tmpl[0] = 0;
    return tmpl;
}
