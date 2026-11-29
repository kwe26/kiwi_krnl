#ifndef _FENV_H
#define _FENV_H
#include <sys/cdefs.h>
__BEGIN_DECLS
#define FE_TONEAREST  0x000
#define FE_DOWNWARD   0x400
#define FE_UPWARD     0x800
#define FE_TOWARDZERO 0xc00
typedef unsigned short fexcept_t;
typedef struct { unsigned short cw, sw; unsigned int pad[6]; } fenv_t;
#define FE_INVALID   0x01
#define FE_DIVBYZERO 0x04
#define FE_OVERFLOW  0x08
#define FE_UNDERFLOW 0x10
#define FE_INEXACT   0x20
#define FE_ALL_EXCEPT 0x3d
#define FE_DFL_ENV   ((const fenv_t *)-1)
int fegetround(void);
int feclearexcept(int e);
int fetestexcept(int e);
int feraiseexcept(int e);
int fegetenv(fenv_t *env);
int fesetenv(const fenv_t *env);
int fesetround(int mode);
__END_DECLS
#endif
