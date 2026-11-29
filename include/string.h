#ifndef _STRING_H
#define _STRING_H
#include <sys/cdefs.h>
#include <stddef.h>
__BEGIN_DECLS
void  *memcpy(void *__restrict d, const void *__restrict s, size_t n);
void  *memmove(void *d, const void *s, size_t n);
void  *memset(void *d, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
void  *memchr(const void *s, int c, size_t n);
void  *memrchr(const void *s, int c, size_t n);
void  *memmem(const void *h, size_t hn, const void *n, size_t nn);
void  *memccpy(void *__restrict d, const void *__restrict s, int c, size_t n);
void  *mempcpy(void *__restrict d, const void *__restrict s, size_t n);
size_t strlen(const char *s);
size_t strnlen(const char *s, size_t n);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
int    strcoll(const char *a, const char *b);
size_t strxfrm(char *__restrict d, const char *__restrict s, size_t n);
char  *strcpy(char *__restrict d, const char *__restrict s);
char  *strncpy(char *__restrict d, const char *__restrict s, size_t n);
char  *stpcpy(char *__restrict d, const char *__restrict s);
char  *stpncpy(char *__restrict d, const char *__restrict s, size_t n);
size_t strlcpy(char *d, const char *s, size_t n);
size_t strlcat(char *d, const char *s, size_t n);
char  *strcat(char *__restrict d, const char *__restrict s);
char  *strncat(char *__restrict d, const char *__restrict s, size_t n);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);
char  *strchrnul(const char *s, int c);
char  *strstr(const char *h, const char *n);
char  *strcasestr(const char *h, const char *n);
char  *strpbrk(const char *s, const char *accept);
size_t strspn(const char *s, const char *accept);
size_t strcspn(const char *s, const char *reject);
char  *strtok(char *__restrict s, const char *__restrict delim);
char  *strtok_r(char *__restrict s, const char *__restrict delim, char **__restrict save);
char  *strsep(char **sp, const char *delim);
char  *strdup(const char *s) __malloc_like;
char  *strndup(const char *s, size_t n) __malloc_like;
char  *strerror(int err);
int    strerror_r(int err, char *buf, size_t n);
char  *strsignal(int sig);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
__END_DECLS
#endif
