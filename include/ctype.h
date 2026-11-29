#ifndef _CTYPE_H
#define _CTYPE_H
#include <sys/cdefs.h>
/* "C" locale, ASCII.  Inline for speed; libc also exports real functions
   (so &isdigit works and other compilers can call them). */
__BEGIN_DECLS
int isalnum(int c);  int isalpha(int c);  int isblank(int c);  int iscntrl(int c);
int isdigit(int c);  int isgraph(int c);  int islower(int c);  int isprint(int c);
int ispunct(int c);  int isspace(int c);  int isupper(int c);  int isxdigit(int c);
int isascii(int c);  int toascii(int c);  int tolower(int c);  int toupper(int c);
__END_DECLS
#ifndef __cplusplus
#define isdigit(c)  ((unsigned)(c) - '0' < 10)
#define isupper(c)  ((unsigned)(c) - 'A' < 26)
#define islower(c)  ((unsigned)(c) - 'a' < 26)
#define isalpha(c)  (((unsigned)(c) | 32) - 'a' < 26)
#define isprint(c)  ((unsigned)(c) - 0x20 < 0x5f)
#define isgraph(c)  ((unsigned)(c) - 0x21 < 0x5e)
#define isascii(c)  (!((c) & ~0x7f))
#define toascii(c)  ((c) & 0x7f)
#endif
#endif
