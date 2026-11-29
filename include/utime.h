#ifndef _UTIME_H
#define _UTIME_H
#include <sys/cdefs.h>
#include <sys/types.h>
struct utimbuf { time_t actime, modtime; };
__BEGIN_DECLS
int utime(const char *path, const struct utimbuf *t);
__END_DECLS
#endif
