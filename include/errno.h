#ifndef _ERRNO_H
#define _ERRNO_H
#include <sys/cdefs.h>
#include <kiwi/abi.h>          /* the codes the kernel returns */
/* further POSIX codes produced by libc (Linux numbering) */
#define ENXIO        6
#define ENOTBLK     15
#define ETXTBSY     26
#define EROFS       30
#define EMLINK      31
#define EDEADLK     35
#define ENOLCK      37
#define ELOOP       40
#define EWOULDBLOCK EAGAIN
#define ENOMSG      42
#define EIDRM       43
#define ENOSTR      60
#define ENODATA     61
#define ETIME       62
#define ENOSR       63
#define ENOLINK     67
#define EPROTO      71
#define EBADMSG     74
#define EOVERFLOW   75
#define EILSEQ      84
#define ENOTSOCK    88
#define EDESTADDRREQ 89
#define EMSGSIZE    90
#define EPROTOTYPE  91
#define ENOPROTOOPT 92
#define EPROTONOSUPPORT 93
#define EOPNOTSUPP  95
#define ENOTSUP     EOPNOTSUPP
#define EAFNOSUPPORT 97
#define EADDRINUSE  98
#define EADDRNOTAVAIL 99
#define ENETDOWN   100
#define ENETUNREACH 101
#define ECONNABORTED 103
#define ECONNRESET 104
#define ENOBUFS    105
#define EISCONN    106
#define ENOTCONN   107
#define ETIMEDOUT  110
#define ECONNREFUSED 111
#define EHOSTUNREACH 113
#define EALREADY   114
#define EINPROGRESS 115
#define ECANCELED  125
__BEGIN_DECLS
extern int errno;
extern char *program_invocation_name, *program_invocation_short_name;
__END_DECLS
#endif
