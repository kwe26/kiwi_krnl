#ifndef _STDDEF_H
#define _STDDEF_H
#include <sys/cdefs.h>

#if defined(__x86_64__) || defined(_M_X64)
typedef unsigned long size_t;
typedef long          ssize_t;     /* POSIX; here so every header sees it */
typedef long          ptrdiff_t;
#else
typedef unsigned int  size_t;
typedef int           ssize_t;     /* POSIX; here so every header sees it */
typedef int           ptrdiff_t;
#endif
#ifndef __cplusplus
# ifdef __WCHAR_TYPE__
typedef __WCHAR_TYPE__ wchar_t;
# else
typedef int          wchar_t;
# endif
#endif
#if defined(__TINYC__)
typedef union { long long __ll; long double __ld; } max_align_t;
#else
typedef struct { long long __ll __attribute__((__aligned__(8)));
                 long double __ld __attribute__((__aligned__(8))); } max_align_t;
#endif

#ifdef __cplusplus
# define NULL nullptr
typedef decltype(nullptr) nullptr_t;
#else
# define NULL ((void *)0)
#endif

#if defined(__GNUC__) && !defined(__TINYC__)
# define offsetof(t, m) __builtin_offsetof(t, m)
#else
# define offsetof(t, m) ((size_t)&((t *)0)->m)
#endif
#endif
