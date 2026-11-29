#ifndef _FCNTL_H
#define _FCNTL_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>
#ifndef SEEK_SET
# define SEEK_SET 0
# define SEEK_CUR 1
# define SEEK_END 2
#endif
/* accepted and ignored by Kiwi's ramfs */
#define O_NOCTTY   0x0100
#define O_NONBLOCK 0x0800
#define O_NDELAY   O_NONBLOCK
#define O_SYNC     0x101000
#define O_DSYNC    0x1000
#define O_CLOEXEC  0x80000
#define O_NOFOLLOW 0x20000
#define O_BINARY   0
#define O_TEXT     0
#define F_DUPFD    0
#define F_GETFD    1
#define F_SETFD    2
#define F_GETFL    3
#define F_SETFL    4
#define F_DUPFD_CLOEXEC 1030
#define FD_CLOEXEC 1
#define AT_FDCWD   (-100)
__BEGIN_DECLS
int open(const char *path, int flags, ...);
int creat(const char *path, mode_t mode);
int fcntl(int fd, int cmd, ...);
__END_DECLS
#endif
