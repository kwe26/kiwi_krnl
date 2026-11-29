/*
 * <sys/cdefs.h> - portability macros shared by every Kiwi header.
 *
 * The headers are compiled by three compilers: gcc (the kernel, libc and
 * programs/), g++ (C++ programs), and TinyCC (/bin/tcc inside Kiwi).
 */
#ifndef _SYS_CDEFS_H
#define _SYS_CDEFS_H

#ifdef __cplusplus
# define __BEGIN_DECLS extern "C" {
# define __END_DECLS   }
# define __restrict    __restrict__
#else
# define __BEGIN_DECLS
# define __END_DECLS
#endif

#if defined(__GNUC__) || defined(__TINYC__)
# define __noreturn       __attribute__((__noreturn__))
# define __printflike(f, a) __attribute__((__format__(__printf__, f, a)))
# define __scanflike(f, a)  __attribute__((__format__(__scanf__, f, a)))
# define __unused         __attribute__((__unused__))
# define __packed         __attribute__((__packed__))
# define __aligned(n)     __attribute__((__aligned__(n)))
# define __deprecated     __attribute__((__deprecated__))
#else
# define __noreturn
# define __printflike(f, a)
# define __scanflike(f, a)
# define __unused
# define __packed
# define __aligned(n)
# define __deprecated
#endif

#if defined(__GNUC__) && !defined(__TINYC__)
# define __returns_twice  __attribute__((__returns_twice__))
# define __malloc_like    __attribute__((__malloc__))
#else
# define __returns_twice
# define __malloc_like
#endif

#define __kiwi_concat(a, b) a ## b
#define __kiwi_str(x)       #x

#endif
