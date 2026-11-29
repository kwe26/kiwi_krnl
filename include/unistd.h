#ifndef _UNISTD_H
#define _UNISTD_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>

#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
#define _POSIX_VERSION 200809L
#define _SC_PAGESIZE        1
#define _SC_PAGE_SIZE       _SC_PAGESIZE
#define _SC_CLK_TCK         2
#define _SC_OPEN_MAX        3
#define _SC_CHILD_MAX       4
#define _SC_ARG_MAX         5
#define _SC_NPROCESSORS_CONF 6
#define _SC_NPROCESSORS_ONLN 7
#define _SC_PHYS_PAGES      8
#define _SC_AVPHYS_PAGES    9
#define _SC_LINE_MAX       10
#define _SC_HOST_NAME_MAX  11
#define _PC_PATH_MAX        1
#define _PC_NAME_MAX        2
#define _PC_PIPE_BUF        3

__BEGIN_DECLS
/* file descriptors */
ssize_t read(int fd, void *buf, size_t n);
ssize_t write(int fd, const void *buf, size_t n);
ssize_t pread(int fd, void *buf, size_t n, off_t off);
ssize_t pwrite(int fd, const void *buf, size_t n, off_t off);
int     close(int fd);
off_t   lseek(int fd, off_t off, int whence);
int     dup(int fd);
int     dup2(int oldfd, int newfd);
int     pipe(int fds[2]);
int     isatty(int fd);
char   *ttyname(int fd);
int     ftruncate(int fd, off_t len);
int     truncate(const char *path, off_t len);
int     fsync(int fd);
int     fdatasync(int fd);
void    sync(void);

/* processes */
pid_t   fork(void);
pid_t   vfork(void);
int     execve(const char *path, char *const argv[], char *const envp[]);
int     execv(const char *path, char *const argv[]);
int     execvp(const char *file, char *const argv[]);
int     execvpe(const char *file, char *const argv[], char *const envp[]);
int     execl(const char *path, const char *arg, ...);
int     execlp(const char *file, const char *arg, ...);
int     execle(const char *path, const char *arg, ...);
void    _exit(int status) __noreturn;
pid_t   getpid(void);
pid_t   getppid(void);
pid_t   getpgid(pid_t pid);
pid_t   getpgrp(void);
int     setpgid(pid_t pid, pid_t pgid);
pid_t   setsid(void);
pid_t   tcgetpgrp(int fd);
int     tcsetpgrp(int fd, pid_t pgrp);
unsigned sleep(unsigned sec);
int     usleep(useconds_t usec);
unsigned alarm(unsigned sec);
int     pause(void);
int     nice(int inc);

/* users: Kiwi has only root */
uid_t   getuid(void);
uid_t   geteuid(void);
gid_t   getgid(void);
gid_t   getegid(void);
int     setuid(uid_t uid);
int     setgid(gid_t gid);
int     getgroups(int n, gid_t *list);
char   *getlogin(void);
int     getlogin_r(char *buf, size_t n);

/* files */
int     access(const char *path, int mode);
int     chdir(const char *path);
int     fchdir(int fd);
char   *getcwd(char *buf, size_t n);
int     unlink(const char *path);
int     rmdir(const char *path);
int     link(const char *a, const char *b);
int     symlink(const char *a, const char *b);
ssize_t readlink(const char *path, char *buf, size_t n);
int     chown(const char *path, uid_t u, gid_t g);
long    pathconf(const char *path, int name);
long    fpathconf(int fd, int name);

/* memory and system */
void   *sbrk(intptr_t incr);
int     brk(void *addr);
int     getpagesize(void);
long    sysconf(int name);
int     gethostname(char *name, size_t n);
int     sethostname(const char *name, size_t n);

/* getopt (also <getopt.h> for getopt_long) */
extern char *optarg;
extern int optind, opterr, optopt;
int     getopt(int argc, char *const argv[], const char *opts);
__END_DECLS
#endif
