#ifndef _MATH_H
#define _MATH_H
#include <sys/cdefs.h>

#if defined(__GNUC__) && !defined(__TINYC__)
# define NAN       __builtin_nanf("")
# define INFINITY  __builtin_inff()
# define HUGE_VAL  __builtin_huge_val()
# define HUGE_VALF __builtin_huge_valf()
# define HUGE_VALL __builtin_huge_vall()
#else
# define NAN       (0.0f / 0.0f)
# define INFINITY  (1.0f / 0.0f)
# define HUGE_VAL  (1.0 / 0.0)
# define HUGE_VALF (1.0f / 0.0f)
# define HUGE_VALL (1.0L / 0.0L)
#endif

#define M_E        2.7182818284590452354
#define M_LOG2E    1.4426950408889634074
#define M_LOG10E   0.43429448190325182765
#define M_LN2      0.69314718055994530942
#define M_LN10     2.30258509299404568402
#define M_PI       3.14159265358979323846
#define M_PI_2     1.57079632679489661923
#define M_PI_4     0.78539816339744830962
#define M_1_PI     0.31830988618379067154
#define M_2_PI     0.63661977236758134308
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2    1.41421356237309504880
#define M_SQRT1_2  0.70710678118654752440

#define FP_NAN       0
#define FP_INFINITE  1
#define FP_ZERO      2
#define FP_SUBNORMAL 3
#define FP_NORMAL    4
#define FP_ILOGB0    (-2147483647 - 1)
#define FP_ILOGBNAN  (-2147483647 - 1)
#define MATH_ERRNO     1
#define MATH_ERREXCEPT 2
#define math_errhandling MATH_ERREXCEPT

typedef long double float_t;     /* x87 evaluates in extended precision */
typedef long double double_t;

__BEGIN_DECLS
int __fpclassifyl(long double x);
int __signbitl(long double x);
__END_DECLS

#ifndef __cplusplus
# if defined(__GNUC__) && !defined(__TINYC__)
#  define isnan(x)      __builtin_isnan(x)
#  define isinf(x)      __builtin_isinf_sign(x)
#  define isfinite(x)   __builtin_isfinite(x)
#  define isnormal(x)   __builtin_isnormal(x)
#  define signbit(x)    __builtin_signbit(x)
#  define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
# else
#  define fpclassify(x) __fpclassifyl((long double)(x))
#  define isnan(x)      (fpclassify(x) == FP_NAN)
#  define isinf(x)      (fpclassify(x) == FP_INFINITE)
#  define isfinite(x)   (fpclassify(x) > FP_INFINITE)
#  define isnormal(x)   (fpclassify(x) == FP_NORMAL)
#  define signbit(x)    __signbitl((long double)(x))
# endif
# define isunordered(a, b)     (isnan(a) || isnan(b))
# define isgreater(a, b)       (!isunordered(a, b) && (a) > (b))
# define isgreaterequal(a, b)  (!isunordered(a, b) && (a) >= (b))
# define isless(a, b)          (!isunordered(a, b) && (a) < (b))
# define islessequal(a, b)     (!isunordered(a, b) && (a) <= (b))
# define islessgreater(a, b)   (!isunordered(a, b) && (a) != (b))
#endif

/* Every function exists in double, float (f) and long double (l) form. */
#define __KIWI_MATH1(name) \
    double name(double x); float name##f(float x); long double name##l(long double x);
#define __KIWI_MATH2(name) \
    double name(double x, double y); float name##f(float x, float y); \
    long double name##l(long double x, long double y);

__BEGIN_DECLS
__KIWI_MATH1(fabs)  __KIWI_MATH1(floor) __KIWI_MATH1(ceil)  __KIWI_MATH1(trunc)
__KIWI_MATH1(round) __KIWI_MATH1(rint)  __KIWI_MATH1(nearbyint)
__KIWI_MATH1(sqrt)  __KIWI_MATH1(cbrt)  __KIWI_MATH1(exp)   __KIWI_MATH1(exp2)
__KIWI_MATH1(expm1) __KIWI_MATH1(log)   __KIWI_MATH1(log2)  __KIWI_MATH1(log10)
__KIWI_MATH1(log1p) __KIWI_MATH1(logb)  __KIWI_MATH1(sin)   __KIWI_MATH1(cos)
__KIWI_MATH1(tan)   __KIWI_MATH1(asin)  __KIWI_MATH1(acos)  __KIWI_MATH1(atan)
__KIWI_MATH1(sinh)  __KIWI_MATH1(cosh)  __KIWI_MATH1(tanh)  __KIWI_MATH1(asinh)
__KIWI_MATH1(acosh) __KIWI_MATH1(atanh) __KIWI_MATH1(erf)   __KIWI_MATH1(erfc)
__KIWI_MATH1(tgamma) __KIWI_MATH1(lgamma)
__KIWI_MATH2(fmod)  __KIWI_MATH2(remainder) __KIWI_MATH2(pow) __KIWI_MATH2(atan2)
__KIWI_MATH2(hypot) __KIWI_MATH2(fmin) __KIWI_MATH2(fmax) __KIWI_MATH2(fdim)
__KIWI_MATH2(copysign) __KIWI_MATH2(nextafter)

double fma(double x, double y, double z);
float  fmaf(float x, float y, float z);
long double fmal(long double x, long double y, long double z);
double modf(double x, double *ip);
float  modff(float x, float *ip);
long double modfl(long double x, long double *ip);
double frexp(double x, int *e);
float  frexpf(float x, int *e);
long double frexpl(long double x, int *e);
double ldexp(double x, int e);
float  ldexpf(float x, int e);
long double ldexpl(long double x, int e);
double scalbn(double x, int e);
float  scalbnf(float x, int e);
long double scalbnl(long double x, int e);
double remquo(double x, double y, int *q);
int    ilogb(double x);
int    ilogbf(float x);
long   lrint(double x);
long   lrintf(float x);
long   lrintl(long double x);
long long llrint(double x);
long   lround(double x);
long   lroundf(float x);
long long llround(double x);
long long llroundf(float x);
double nan(const char *tag);
float  nanf(const char *tag);
long double nanl(const char *tag);
__END_DECLS
#undef __KIWI_MATH1
#undef __KIWI_MATH2

#ifdef __cplusplus
/* C++: classification as overloaded functions instead of macros */
extern "C++" {
inline int  fpclassify(double x) { return __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x); }
inline bool isnan(float x) { return __builtin_isnan(x); }
inline bool isnan(double x) { return __builtin_isnan(x); }
inline bool isnan(long double x) { return __builtin_isnan(x); }
inline bool isinf(float x) { return __builtin_isinf(x); }
inline bool isinf(double x) { return __builtin_isinf(x); }
inline bool isinf(long double x) { return __builtin_isinf(x); }
inline bool isfinite(float x) { return __builtin_isfinite(x); }
inline bool isfinite(double x) { return __builtin_isfinite(x); }
inline bool isfinite(long double x) { return __builtin_isfinite(x); }
inline bool isnormal(double x) { return __builtin_isnormal(x); }
inline bool signbit(float x) { return __builtin_signbit(x); }
inline bool signbit(double x) { return __builtin_signbit(x); }
inline bool signbit(long double x) { return __builtin_signbit(x); }
}
#endif
#endif
