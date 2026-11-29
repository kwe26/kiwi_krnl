#ifndef _SETJMP_H
#define _SETJMP_H
#include <sys/cdefs.h>
typedef unsigned int jmp_buf[6];   /* ebx esi edi ebp esp eip */
typedef unsigned int sigjmp_buf[7];
__BEGIN_DECLS
int  setjmp(jmp_buf env) __returns_twice;
void longjmp(jmp_buf env, int val) __noreturn;
int  _setjmp(jmp_buf env) __returns_twice;
void _longjmp(jmp_buf env, int val) __noreturn;
int  sigsetjmp(sigjmp_buf env, int savemask) __returns_twice;
void siglongjmp(sigjmp_buf env, int val) __noreturn;
__END_DECLS
#endif
