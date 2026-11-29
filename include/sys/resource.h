#ifndef _SYS_RESOURCE_H
#define _SYS_RESOURCE_H
#include <sys/cdefs.h>
#include <sys/time.h>
typedef unsigned long rlim_t;
#define RLIM_INFINITY (~0UL)
#define RLIMIT_CPU    0
#define RLIMIT_FSIZE  1
#define RLIMIT_DATA   2
#define RLIMIT_STACK  3
#define RLIMIT_CORE   4
#define RLIMIT_NOFILE 7
#define RLIMIT_AS     9
#define RUSAGE_SELF     0
#define RUSAGE_CHILDREN (-1)
struct rlimit { rlim_t rlim_cur, rlim_max; };
struct rusage { struct timeval ru_utime, ru_stime; long ru_maxrss; };
__BEGIN_DECLS
int getrlimit(int res, struct rlimit *r);
int setrlimit(int res, const struct rlimit *r);
int getrusage(int who, struct rusage *u);
__END_DECLS
#endif
