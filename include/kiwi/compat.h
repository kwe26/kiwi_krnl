/* Limited Linux-to-Kiwi compatibility ABI and live trace records. */
#ifndef _KIWI_COMPAT_H
#define _KIWI_COMPAT_H

#include <stdint.h>

#define COMPAT_TRACE_MAX 64
#define COMPAT_TRACE_GET_SEQ 0x4300  /* returns total events recorded */
#define COMPAT_TRACE_CLEAR   0x4301  /* clear ring and sequence */

struct kiwi_compat_trace {
    uint32_t sequence;       /* monotonically increasing event number */
    int32_t  pid;
    uint32_t linux_nr;
    uint32_t kiwi_nr;        /* UINT32_MAX = no direct Kiwi syscall equivalent */
    uint32_t arg0, arg1, arg2;
    int32_t  result;
    char     linux_name[24];
    char     kiwi_name[24];
};

#endif
