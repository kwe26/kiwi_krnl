#ifndef _ALLOCA_H
#define _ALLOCA_H
#include <sys/cdefs.h>
#include <stddef.h>
#if defined(__GNUC__) && !defined(__TINYC__)
# define alloca __builtin_alloca
#else
__BEGIN_DECLS
void *alloca(size_t n);      /* TinyCC: provided by libtcc1.a */
__END_DECLS
#endif
#endif
