#ifndef _SYS_IOCTL_H
#define _SYS_IOCTL_H
#include <sys/cdefs.h>
#include <kiwi/abi.h>
#ifndef FIONBIO
#define FIONBIO 0x5421
#endif
__BEGIN_DECLS
int ioctl(int fd, int req, ...);
__END_DECLS
#endif
