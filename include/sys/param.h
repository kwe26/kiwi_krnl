#ifndef _SYS_PARAM_H
#define _SYS_PARAM_H
#include <limits.h>
#include <endian.h>
#define MAXPATHLEN  PATH_MAX
#define MAXHOSTNAMELEN 64
#define NOFILE      OPEN_MAX
#define HZ          100
#define NBBY        8
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#define howmany(x, y) (((x) + ((y) - 1)) / (y))
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))
#define powerof2(x) ((((x) - 1) & (x)) == 0)
#define nitems(a)   (sizeof(a) / sizeof((a)[0]))
#endif
