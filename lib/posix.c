/*
 * POSIX and BSD odds and ends on top of Kiwi's system calls: users,
 * exec*, access, fcntl, getopt, signals (raise-only handlers), pwd/grp,
 * err(3), locale, fnmatch, libgen, dirent extras, readv/writev, limits.
 */
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <signal.h>
#include <dirent.h>
#include <getopt.h>
#include <pwd.h>
#include <grp.h>
#include <err.h>
#include <locale.h>
#include <fnmatch.h>
#include <libgen.h>
#include <limits.h>
#include <sched.h>
#include <utime.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <kiwi/kiwi.h>

/* The kernel uses one private group per account. */
static int pw_iter;
static struct kiwi_account info;
static struct passwd pw;
static struct group gr;
static char home[64];
uid_t getuid(void) { return kiwi_syscall(SYS_account, ACCOUNT_UID, 0, 0, 0, 0); }
uid_t geteuid(void) { return getuid(); }
gid_t getgid(void) { return getuid(); }
gid_t getegid(void) { return getuid(); }
int setuid(uid_t uid) {
    int r = kiwi_syscall(SYS_account, ACCOUNT_DROP, uid, 0, 0, 0);
    if (r < 0) { errno = -r; return -1; }
    return 0;
}
int setgid(gid_t gid) { return gid == getgid() ? 0 : (errno = EPERM, -1); }
int getgroups(int n, gid_t *list) { if (n > 0) list[0] = getgid(); return 1; }
struct passwd *getpwuid(uid_t uid) {
    if (kiwi_syscall(SYS_account, ACCOUNT_INFO, uid, (long)&info, 0, 0) < 0) { errno = ENOENT; return NULL; }
    snprintf(home, sizeof home, uid ? "/home/%s" : "/root", info.name);
    pw = (struct passwd){info.name, "x", uid, uid, uid ? info.name : "Kiwi administrator", home, "/bin/kbash"};
    return &pw;
}
struct passwd *getpwnam(const char *name) {
    for (uid_t i = 0; getpwuid(i); ++i) if (!strcmp(info.name, name)) return &pw;
    return NULL;
}
struct passwd *getpwent(void) { return getpwuid(pw_iter++); }
void setpwent(void) { pw_iter = 0; }
void endpwent(void) { pw_iter = 0; }
char *getlogin(void) { return getpwuid(getuid())->pw_name; }
int getlogin_r(char *buf, size_t n) { return strlcpy(buf, getlogin(), n) >= n ? ERANGE : 0; }
struct group *getgrgid(gid_t gid) {
    static char *empty[] = {NULL};
    if (!getpwuid(gid)) return NULL;
    gr = (struct group){info.name, "x", gid, empty};
    return &gr;
}
struct group *getgrnam(const char *name) { return getpwnam(name) ? getgrgid(pw.pw_gid) : NULL; }

/* ---- processes ---- */
pid_t vfork(void) { return fork(); }
pid_t getpgrp(void) { return getpgid(0); }
pid_t getpgid(pid_t pid)
{
    struct kiwi_procinfo ps[64];
    int n = kiwi_ps(ps, 64);
    if (!pid)
        pid = getpid();
    for (int i = 0; i < n; i++)
        if (ps[i].pid == pid)
            return ps[i].pgid;
    errno = ESRCH;
    return -1;
}
pid_t setsid(void) { return setpgid(0, 0) < 0 ? -1 : getpid(); }
pid_t tcgetpgrp(int fd) { (void)fd; return getpgrp(); }
int   tcsetpgrp(int fd, pid_t pgrp) { return tty_set_fg(fd, pgrp); }
int   nice(int inc) { (void)inc; return 0; }
unsigned alarm(unsigned sec) { (void)sec; return 0; }
int   pause(void) { for (;;) kiwi_sleep_ms(1000000); }
int   sched_yield(void) { return kiwi_sleep_ms(0); }

/* search /bin then /usr/bin, or $PATH when set */
static int exec_search(const char *file, char *const argv[], char *const envp[])
{
    if (strchr(file, '/'))
        return execve(file, argv, envp);
    const char *path = getenv("PATH");
    if (!path || !*path)
        path = "/bin:/usr/bin";
    char buf[PATH_MAX];
    int err = ENOENT;
    while (*path) {
        size_t l = strcspn(path, ":");
        snprintf(buf, sizeof buf, "%.*s/%s", (int)l, path, file);
        execve(buf, argv, envp);
        if (errno != ENOENT)
            err = errno;
        path += l;
        if (*path == ':')
            path++;
    }
    errno = err;
    return -1;
}

int execvp(const char *file, char *const argv[]) { return exec_search(file, argv, environ); }
int execvpe(const char *file, char *const argv[], char *const envp[]) { return exec_search(file, argv, envp); }

#define COLLECT_ARGS(first, extra)                         \
    va_list ap;                                            \
    int n = 1;                                             \
    va_start(ap, first);                                   \
    while (va_arg(ap, char *))                             \
        n++;                                               \
    va_end(ap);                                            \
    char **argv = alloca((size_t)(n + 1) * sizeof *argv);  \
    argv[0] = (char *)(first);                             \
    va_start(ap, first);                                   \
    for (int i = 1; i <= n; i++)                           \
        argv[i] = va_arg(ap, char *);                      \
    extra                                                  \
    va_end(ap)

int execl(const char *path, const char *arg, ...)
{
    COLLECT_ARGS(arg, );
    return execve(path, argv, environ);
}

int execlp(const char *file, const char *arg, ...)
{
    COLLECT_ARGS(arg, );
    return exec_search(file, argv, environ);
}

int execle(const char *path, const char *arg, ...)
{
    char **envp;
    COLLECT_ARGS(arg, envp = va_arg(ap, char **););
    return execve(path, argv, envp);
}

/* ---- files ---- */
int access(const char *path, int mode)
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    if ((mode & X_OK) && !S_ISDIR(st.st_mode) && S_ISREG(st.st_mode)) {
        /* executable if ELF or #! */
        char m[4] = { 0 };
        int fd = open(path, O_RDONLY);
        if (fd >= 0) {
            read(fd, m, 4);
            close(fd);
        }
        if (memcmp(m, "\177ELF", 4) && memcmp(m, "#!", 2)) {
            errno = EACCES;
            return -1;
        }
    }
    return 0;
}

int lstat(const char *path, struct stat *st) { return stat(path, st); }
int chmod(const char *path, mode_t m) { struct stat st; (void)m; return stat(path, &st); }
int fchmod(int fd, mode_t m) { struct stat st; (void)m; return fstat(fd, &st); }
int chown(const char *path, uid_t u, gid_t g) { struct stat st; (void)u; (void)g; return stat(path, &st); }
mode_t umask(mode_t mask) { static mode_t cur = 022; mode_t o = cur; cur = mask & 0777; return o; }
int mkfifo(const char *path, mode_t m) { (void)path; (void)m; errno = ENOSYS; return -1; }
int link(const char *a, const char *b) { (void)a; (void)b; errno = ENOSYS; return -1; }
int symlink(const char *a, const char *b) { (void)a; (void)b; errno = ENOSYS; return -1; }
ssize_t readlink(const char *path, char *buf, size_t n) { (void)path; (void)buf; (void)n; errno = EINVAL; return -1; }
int fsync(int fd) { struct stat st; return fstat(fd, &st); }
int fdatasync(int fd) { return fsync(fd); }
void sync(void) { }
int fchdir(int fd) { (void)fd; errno = ENOSYS; return -1; }
int utime(const char *path, const struct utimbuf *t) { struct stat st; (void)t; return stat(path, &st); }

int truncate(const char *path, off_t len)
{
    int fd = open(path, O_WRONLY);
    if (fd < 0)
        return -1;
    int r = ftruncate(fd, len);
    close(fd);
    return r;
}

ssize_t pread(int fd, void *buf, size_t n, off_t off)
{
    off_t cur = lseek(fd, 0, SEEK_CUR);
    if (cur < 0 || lseek(fd, off, SEEK_SET) < 0)
        return -1;
    ssize_t r = read(fd, buf, n);
    lseek(fd, cur, SEEK_SET);
    return r;
}

ssize_t pwrite(int fd, const void *buf, size_t n, off_t off)
{
    off_t cur = lseek(fd, 0, SEEK_CUR);
    if (cur < 0 || lseek(fd, off, SEEK_SET) < 0)
        return -1;
    ssize_t r = write(fd, buf, n);
    lseek(fd, cur, SEEK_SET);
    return r;
}

ssize_t readv(int fd, const struct iovec *iov, int n)
{
    ssize_t total = 0;
    for (int i = 0; i < n; i++) {
        ssize_t r = read(fd, iov[i].iov_base, iov[i].iov_len);
        if (r < 0)
            return total ? total : -1;
        total += r;
        if ((size_t)r < iov[i].iov_len)
            break;
    }
    return total;
}

ssize_t writev(int fd, const struct iovec *iov, int n)
{
    ssize_t total = 0;
    for (int i = 0; i < n; i++) {
        ssize_t r = write(fd, iov[i].iov_base, iov[i].iov_len);
        if (r < 0)
            return total ? total : -1;
        total += r;
    }
    return total;
}

/* fcntl: descriptor duplication; flags are accepted and ignored */
int fcntl(int fd, int cmd, ...)
{
    va_list ap;
    va_start(ap, cmd);
    int arg = va_arg(ap, int);
    va_end(ap);
    switch (cmd) {
    case F_DUPFD:
    case F_DUPFD_CLOEXEC:
        for (int n = arg; n < OPEN_MAX; n++) {
            struct stat st;
            if (fstat(n, &st) < 0 && errno == EBADF)
                return dup2(fd, n);
        }
        errno = EMFILE;
        return -1;
    case F_GETFD: case F_SETFD: case F_SETFL:
        return 0;
    case F_GETFL:
        return O_RDWR;
    }
    errno = EINVAL;
    return -1;
}

char *ttyname(int fd) { return isatty(fd) ? "/dev/tty" : 0; }

/* ---- system information ---- */
int getpagesize(void) { return 4096; }

long sysconf(int name)
{
    struct kiwi_kzstat z;
    switch (name) {
    case _SC_PAGESIZE:   return 4096;
    case _SC_CLK_TCK:    return 100;
    case _SC_OPEN_MAX:   return OPEN_MAX;
    case _SC_CHILD_MAX:  return CHILD_MAX;
    case _SC_ARG_MAX:    return ARG_MAX;
    case _SC_LINE_MAX:   return LINE_MAX;
    case _SC_HOST_NAME_MAX: return HOST_NAME_MAX;
    case _SC_NPROCESSORS_CONF:
    case _SC_NPROCESSORS_ONLN: return 1;
    case _SC_PHYS_PAGES:  return kz_stat(&z) < 0 ? -1 : (long)z.total_frames;
    case _SC_AVPHYS_PAGES: return kz_stat(&z) < 0 ? -1 : (long)z.free_frames;
    }
    errno = EINVAL;
    return -1;
}

long pathconf(const char *path, int name)
{
    (void)path;
    return name == _PC_PATH_MAX ? PATH_MAX : name == _PC_NAME_MAX ? NAME_MAX :
           name == _PC_PIPE_BUF ? PIPE_BUF : (errno = EINVAL, -1);
}
long fpathconf(int fd, int name) { (void)fd; return pathconf("/", name); }

static char hostname[HOST_NAME_MAX + 1];
int gethostname(char *name, size_t n)
{
    if (!hostname[0]) {
        struct utsname u;
        strlcpy(hostname, uname(&u) == 0 ? u.nodename : "kiwi", sizeof hostname);
    }
    strlcpy(name, hostname, n);
    return 0;
}
int sethostname(const char *name, size_t n)
{
    if (n > HOST_NAME_MAX) { errno = EINVAL; return -1; }
    memcpy(hostname, name, n);
    hostname[n] = 0;
    return 0;
}

int brk(void *addr)
{
    void *cur = sbrk(0);
    return sbrk((char *)addr - (char *)cur) == (void *)-1 ? -1 : 0;
}

int getrlimit(int res, struct rlimit *r)
{
    r->rlim_cur = r->rlim_max = res == RLIMIT_NOFILE ? OPEN_MAX :
                                res == RLIMIT_STACK ? 8u << 20 : RLIM_INFINITY;
    return 0;
}
int setrlimit(int res, const struct rlimit *r) { (void)res; (void)r; return 0; }
int getrusage(int who, struct rusage *u)
{
    (void)who;
    memset(u, 0, sizeof *u);
    clock_t c = clock();
    u->ru_utime.tv_sec = c / 1000;
    u->ru_utime.tv_usec = (c % 1000) * 1000;
    return 0;
}

/* ---- signals: handlers run for raise(); the kernel only terminates ---- */
static sighandler_t handlers[NSIG];

sighandler_t signal(int sig, sighandler_t fn)
{
    if (sig <= 0 || sig >= NSIG || sig == SIGKILL || sig == SIGSTOP) {
        errno = EINVAL;
        return SIG_ERR;
    }
    sighandler_t old = handlers[sig];
    handlers[sig] = fn;
    return old;
}

int sigaction(int sig, const struct sigaction *act, struct sigaction *old)
{
    if (sig <= 0 || sig >= NSIG) {
        errno = EINVAL;
        return -1;
    }
    if (old) {
        memset(old, 0, sizeof *old);
        old->sa_handler = handlers[sig];
    }
    if (act && signal(sig, act->sa_handler) == SIG_ERR)
        return -1;
    return 0;
}

int raise(int sig)
{
    if (sig <= 0 || sig >= NSIG) {
        errno = EINVAL;
        return -1;
    }
    sighandler_t h = handlers[sig];
    if (h == SIG_IGN)
        return 0;
    if (h != SIG_DFL) {
        h(sig);
        return 0;
    }
    if (sig == SIGCHLD || sig == SIGWINCH || sig == SIGCONT)
        return 0;
    if (sig == SIGABRT)
        return 0;           /* abort() prints and exits itself */
    return kill(getpid(), sig);
}

int killpg(pid_t pgrp, int sig) { return kill(-pgrp, sig); }
int sigprocmask(int how, const sigset_t *set, sigset_t *old) { (void)how; (void)set; if (old) *old = 0; return 0; }
int sigemptyset(sigset_t *s) { *s = 0; return 0; }
int sigfillset(sigset_t *s) { *s = ~0UL; return 0; }
int sigaddset(sigset_t *s, int sig) { *s |= 1UL << sig; return 0; }
int sigdelset(sigset_t *s, int sig) { *s &= ~(1UL << sig); return 0; }
int sigismember(const sigset_t *s, int sig) { return (*s >> sig) & 1; }
void psignal(int sig, const char *s)
{
    if (s && *s)
        fprintf(stderr, "%s: %s\n", s, strsignal(sig));
    else
        fprintf(stderr, "%s\n", strsignal(sig));
}

/* ---- err.h ---- */
void vwarn(const char *fmt, va_list ap)
{
    int e = errno;
    fprintf(stderr, "%s: ", program_invocation_short_name);
    if (fmt) {
        vfprintf(stderr, fmt, ap);
        fputs(": ", stderr);
    }
    fprintf(stderr, "%s\n", strerror(e));
}
void vwarnx(const char *fmt, va_list ap)
{
    fprintf(stderr, "%s: ", program_invocation_short_name);
    if (fmt)
        vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}
void verr(int status, const char *fmt, va_list ap) { vwarn(fmt, ap); exit(status); }
void verrx(int status, const char *fmt, va_list ap) { vwarnx(fmt, ap); exit(status); }
void warn(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vwarn(fmt, ap); va_end(ap); }
void warnx(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vwarnx(fmt, ap); va_end(ap); }
void err(int status, const char *fmt, ...) { va_list ap; va_start(ap, fmt); verr(status, fmt, ap); }
void errx(int status, const char *fmt, ...) { va_list ap; va_start(ap, fmt); verrx(status, fmt, ap); }

/* ---- locale: just "C" ---- */
char *setlocale(int category, const char *locale)
{
    (void)category;
    if (!locale || !*locale || !strcmp(locale, "C") || !strcmp(locale, "POSIX") ||
        !strcmp(locale, "C.UTF-8") || !strcmp(locale, "C.utf8"))
        return "C";
    return 0;
}

struct lconv *localeconv(void)
{
    static struct lconv c = {
        ".", "", "", "", "", "", "", "", "", "",
        127, 127, 127, 127, 127, 127, 127, 127,
    };
    return &c;
}

/* ---- getopt / getopt_long ---- */
char *optarg;
int optind = 1, opterr = 1, optopt;
static int optpos = 1;

int getopt(int argc, char *const argv[], const char *opts)
{
    if (optind >= argc || !argv[optind] || argv[optind][0] != '-' || !argv[optind][1])
        return -1;
    if (!strcmp(argv[optind], "--")) {
        optind++;
        return -1;
    }
    int c = argv[optind][optpos];
    const char *spec = strchr(opts, c);
    int colon = opts[0] == ':';
    if (c == ':' || !spec) {
        optopt = c;
        if (opterr && !colon)
            fprintf(stderr, "%s: invalid option -- '%c'\n", program_invocation_short_name, c);
        if (!argv[optind][++optpos]) { optind++; optpos = 1; }
        return '?';
    }
    if (spec[1] == ':') {
        if (argv[optind][optpos + 1]) {
            optarg = &argv[optind][optpos + 1];
        } else if (spec[2] == ':') {
            optarg = 0;
        } else if (optind + 1 < argc) {
            optarg = argv[++optind];
        } else {
            optopt = c;
            optind++;
            optpos = 1;
            if (opterr && !colon)
                fprintf(stderr, "%s: option requires an argument -- '%c'\n",
                        program_invocation_short_name, c);
            return colon ? ':' : '?';
        }
        optind++;
        optpos = 1;
        return c;
    }
    if (!argv[optind][++optpos]) {
        optind++;
        optpos = 1;
    }
    return c;
}

static int long_opt(int argc, char *const argv[], const char *arg,
                    const struct option *lo, int *index)
{
    size_t l = strcspn(arg, "=");
    int match = -1;
    for (int i = 0; lo[i].name; i++)
        if (!strncmp(lo[i].name, arg, l)) {
            if (strlen(lo[i].name) == l) { match = i; break; }
            match = match == -1 ? i : -2;
        }
    optind++;
    if (match < 0) {
        if (opterr)
            fprintf(stderr, "%s: %s option '--%.*s'\n", program_invocation_short_name,
                    match == -1 ? "unrecognized" : "ambiguous", (int)l, arg);
        return '?';
    }
    const struct option *o = &lo[match];
    if (index)
        *index = match;
    optarg = 0;
    if (arg[l] == '=') {
        if (o->has_arg == no_argument) {
            if (opterr)
                fprintf(stderr, "%s: option '--%s' doesn't allow an argument\n",
                        program_invocation_short_name, o->name);
            return '?';
        }
        optarg = (char *)arg + l + 1;
    } else if (o->has_arg == required_argument) {
        if (optind >= argc) {
            if (opterr)
                fprintf(stderr, "%s: option '--%s' requires an argument\n",
                        program_invocation_short_name, o->name);
            return '?';
        }
        optarg = argv[optind++];
    }
    if (o->flag) {
        *o->flag = o->val;
        return 0;
    }
    return o->val;
}

int getopt_long(int argc, char *const argv[], const char *opts,
                const struct option *lo, int *index)
{
    if (optind < argc && argv[optind] && optpos == 1 &&
        argv[optind][0] == '-' && argv[optind][1] == '-' && argv[optind][2])
        return long_opt(argc, argv, argv[optind] + 2, lo, index);
    return getopt(argc, argv, opts);
}

int getopt_long_only(int argc, char *const argv[], const char *opts,
                     const struct option *lo, int *index)
{
    if (optind < argc && argv[optind] && optpos == 1 && argv[optind][0] == '-' &&
        argv[optind][1] && strcmp(argv[optind], "--")) {
        const char *a = argv[optind] + (argv[optind][1] == '-' ? 2 : 1);
        if (argv[optind][1] == '-' || strlen(a) > 1 || !strchr(opts, a[0]))
            return long_opt(argc, argv, a, lo, index);
    }
    return getopt(argc, argv, opts);
}

/* ---- libgen.h ---- */
char *basename(char *path)
{
    if (!path || !*path)
        return ".";
    size_t l = strlen(path);
    while (l > 1 && path[l - 1] == '/')
        path[--l] = 0;
    char *s = strrchr(path, '/');
    return s && s[1] ? s + 1 : path;
}

char *dirname(char *path)
{
    if (!path || !*path)
        return ".";
    size_t l = strlen(path);
    while (l > 1 && path[l - 1] == '/')
        l--;
    while (l > 0 && path[l - 1] != '/')
        l--;
    if (!l)
        return ".";
    while (l > 1 && path[l - 1] == '/')
        l--;
    path[l] = 0;
    return path;
}

/* ---- fnmatch.h: shell patterns * ? [a-z] [!x] ---- */
int fnmatch(const char *p, const char *s, int flags)
{
    const char *start = s;
    for (; *p; p++, s++) {
        int fold = flags & FNM_CASEFOLD;
        if ((flags & FNM_PERIOD) && *s == '.' && *p != '.' &&
            (s == start || ((flags & FNM_PATHNAME) && s[-1] == '/')))
            return FNM_NOMATCH;
        switch (*p) {
        case '?':
            if (!*s || ((flags & FNM_PATHNAME) && *s == '/'))
                return FNM_NOMATCH;
            break;
        case '*':
            while (p[1] == '*')
                p++;
            if (!p[1])
                return (flags & FNM_PATHNAME) && strchr(s, '/') ? FNM_NOMATCH : 0;
            for (; *s; s++) {
                if (!fnmatch(p + 1, s, flags & ~FNM_PERIOD))
                    return 0;
                if ((flags & FNM_PATHNAME) && *s == '/')
                    break;
            }
            return FNM_NOMATCH;
        case '[': {
            if (!*s)
                return FNM_NOMATCH;
            const char *q = p + 1;
            int neg = *q == '!' || *q == '^', hit = 0;
            if (neg) q++;
            unsigned char c = (unsigned char)(fold ? tolower((unsigned char)*s) : *s);
            do {
                unsigned char lo = (unsigned char)*q, hi = lo;
                if (q[1] == '-' && q[2] && q[2] != ']') {
                    hi = (unsigned char)q[2];
                    q += 2;
                }
                if (fold) { lo = (unsigned char)tolower(lo); hi = (unsigned char)tolower(hi); }
                if (c >= lo && c <= hi)
                    hit = 1;
                q++;
            } while (*q && *q != ']');
            if (!*q || hit == neg)
                return FNM_NOMATCH;
            p = q;
            break;
        }
        case '\\':
            if (!(flags & FNM_NOESCAPE) && p[1])
                p++;
            /* fall through */
        default:
            if (fold ? tolower((unsigned char)*p) != tolower((unsigned char)*s) : *p != *s)
                return FNM_NOMATCH;
        }
    }
    return *s ? FNM_NOMATCH : 0;
}
