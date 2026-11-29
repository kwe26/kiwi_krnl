#ifndef _SYS_MMAN_H
#define _SYS_MMAN_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>
__BEGIN_DECLS
#define MAP_FAILED ((void *)-1)
/* Kiwi supports anonymous memory and device mappings (/dev/fb0). */
void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int   munmap(void *addr, size_t len);
/* every mapped page is readable, writable and executable on Kiwi (no NX
   on 32-bit x86 without PAE): these succeed without changing anything */
int   mprotect(void *addr, size_t len, int prot);
int   msync(void *addr, size_t len, int flags);
int   madvise(void *addr, size_t len, int advice);
#define MS_ASYNC      1
#define MS_SYNC       4
#define MS_INVALIDATE 2
#define MADV_NORMAL   0
#define MADV_DONTNEED 4
/* POSIX shared memory over /dev/shm (see <kiwi/shm.h>): shm_open() then
   ftruncate() to size it, then mmap(MAP_SHARED).  A segment lives while any
   descriptor is bound to it; shm_unlink() is accepted and does nothing. */
int   shm_open(const char *name, int oflag, mode_t mode);
int   shm_unlink(const char *name);
__END_DECLS
#endif
