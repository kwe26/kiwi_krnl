#ifndef _LIMITS_H
#define _LIMITS_H
#define CHAR_BIT   8
#define SCHAR_MIN  (-128)
#define SCHAR_MAX  127
#define UCHAR_MAX  255
#ifdef __CHAR_UNSIGNED__
# define CHAR_MIN  0
# define CHAR_MAX  UCHAR_MAX
#else
# define CHAR_MIN  SCHAR_MIN
# define CHAR_MAX  SCHAR_MAX
#endif
#define MB_LEN_MAX 4
#define SHRT_MIN   (-32768)
#define SHRT_MAX   32767
#define USHRT_MAX  65535
#define INT_MIN    (-2147483647 - 1)
#define INT_MAX    2147483647
#define UINT_MAX   4294967295U
#define LONG_MIN   (-2147483647L - 1)
#define LONG_MAX   2147483647L
#define ULONG_MAX  4294967295UL
#define LLONG_MIN  (-9223372036854775807LL - 1)
#define LLONG_MAX  9223372036854775807LL
#define ULLONG_MAX 18446744073709551615ULL
#define SSIZE_MAX  INT_MAX
#define LONG_BIT   32
#define WORD_BIT   32

/* POSIX limits as Kiwi implements them */
#define PATH_MAX     256
#define NAME_MAX     63
#define PIPE_BUF     4096
#define OPEN_MAX     64     /* per-process file descriptors */
#define CHILD_MAX    64     /* process table size */
#define ARG_MAX      65536
#define LINE_MAX     2048
#define HOST_NAME_MAX 31
#define LOGIN_NAME_MAX 32
#define PAGESIZE     4096
#define PAGE_SIZE    PAGESIZE
#define IOV_MAX      64
#define NGROUPS_MAX  1
#define TZNAME_MAX   6
#define _POSIX_PATH_MAX 256
#define _POSIX_ARG_MAX  4096
#endif
