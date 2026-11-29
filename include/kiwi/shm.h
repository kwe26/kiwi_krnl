/*
 * <kiwi/shm.h> - named shared memory segments (/dev/shm).
 *
 * Open /dev/shm, bind the descriptor to a segment with SHM_OPEN, then
 * mmap() it.  Segments are shared between processes by name, are never
 * compressed or swapped, and are freed when the last descriptor bound to
 * them is closed.  Keep the descriptor open while the mapping is in use.
 * Reading /dev/shm without binding lists the segments.
 *
 * The POSIX shm_open()/shm_unlink() in <sys/mman.h> are built on this.
 */
#ifndef _KIWI_SHM_H
#define _KIWI_SHM_H
#include <stdint.h>

#define SHM_NAME_MAX  32
#define SHM_MAX_SIZE  (16u << 20)   /* per segment */
#define SHM_MAX_SEGS  96

#define SHM_OPEN    0x5300      /* arg: struct kiwi_shm_open *; returns size */
#define SHM_RESIZE  0x5301      /* arg: new size in bytes (grow only) */
#define SHM_STAT    0x5302      /* arg: struct kiwi_shm_stat * */

#define SHM_CREATE  1           /* create if missing */
#define SHM_EXCL    2           /* with CREATE: fail if it exists */

struct kiwi_shm_open {
    char     name[SHM_NAME_MAX];
    uint32_t size;              /* with SHM_CREATE: initial size (may be 0) */
    uint32_t flags;
};

struct kiwi_shm_stat {
    char     name[SHM_NAME_MAX];
    uint32_t size;
    uint32_t refs;              /* descriptors bound to the segment */
    int32_t  creator;           /* pid */
};
#endif
