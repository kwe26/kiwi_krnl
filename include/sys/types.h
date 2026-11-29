#ifndef _SYS_TYPES_H
#define _SYS_TYPES_H
#include <sys/cdefs.h>
#include <stddef.h>
#include <stdint.h>
typedef int       pid_t;
typedef long      off_t;
typedef long long off64_t;
typedef long long loff_t;
typedef uint32_t  mode_t;
typedef uint32_t  ino_t;
typedef uint32_t  dev_t;
typedef uint32_t  nlink_t;
typedef int       uid_t;
typedef int       gid_t;
typedef int       id_t;
typedef long long time_t;
typedef long      suseconds_t;
typedef unsigned  useconds_t;
typedef long      clock_t;
typedef int       clockid_t;
typedef int       timer_t;
typedef long      blksize_t;
typedef long      blkcnt_t;
typedef int       key_t;
typedef char     *caddr_t;
typedef unsigned char  u_char;
typedef unsigned short u_short;
typedef unsigned int   u_int;
typedef unsigned long  u_long;
typedef unsigned char  uchar;
typedef unsigned short ushort;
typedef unsigned int   uint;
typedef unsigned long  ulong;
typedef uint8_t  u_int8_t;
typedef uint16_t u_int16_t;
typedef uint32_t u_int32_t;
typedef uint64_t u_int64_t;
#endif
