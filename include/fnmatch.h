#ifndef _FNMATCH_H
#define _FNMATCH_H
#include <sys/cdefs.h>
#define FNM_NOMATCH  1
#define FNM_NOESCAPE 0x01
#define FNM_PATHNAME 0x02
#define FNM_PERIOD   0x04
#define FNM_CASEFOLD 0x10
__BEGIN_DECLS
int fnmatch(const char *pattern, const char *string, int flags);
__END_DECLS
#endif
