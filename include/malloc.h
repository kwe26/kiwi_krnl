#ifndef _MALLOC_H
#define _MALLOC_H
#include <sys/cdefs.h>
#include <stddef.h>
__BEGIN_DECLS
size_t malloc_usable_size(void *p);
void  *memalign(size_t align, size_t n);
void  *malloc(size_t n);
void  *calloc(size_t n, size_t sz);
void  *realloc(void *p, size_t n);
void   free(void *p);
__END_DECLS
#endif
