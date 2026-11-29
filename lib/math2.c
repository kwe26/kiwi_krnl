/*
 * The rest of <math.h>: special functions, rounding helpers, IEEE
 * classification, <fenv.h> exceptions, and the float (f) and long double
 * (l) variants.  The variants compute in double: long double results are
 * correct to double precision only.
 */
#include <math.h>
#include <fenv.h>
#include <stdint.h>
#include <string.h>

union ld_bits { long double f; struct { uint64_t m; uint16_t se; } b; };

int __fpclassifyl(long double x)
{
    union ld_bits u = { x };
    int e = u.b.se & 0x7fff;
    if (e == 0x7fff)
        return (u.b.m << 1) ? FP_NAN : FP_INFINITE;
    if (e == 0)
        return u.b.m ? FP_SUBNORMAL : FP_ZERO;
    return FP_NORMAL;
}

int __signbitl(long double x)
{
    union ld_bits u = { x };
    return u.b.se >> 15;
}

double nearbyint(double x) { return rint(x); }
double fdim(double x, double y) { return isnan(x) || isnan(y) ? x + y : x > y ? x - y : 0; }
double fma(double x, double y, double z) { return (double)((long double)x * y + z); }
double scalbn(double x, int e) { return ldexp(x, e); }
long   lround(double x) { return (long)round(x); }
long long llround(double x) { return (long long)round(x); }
long long llrint(double x) { return (long long)rint(x); }
double nan(const char *tag) { (void)tag; return NAN; }

double remainder(double x, double y)
{
    if (isnan(x) || isnan(y) || isinf(x) || y == 0)
        return NAN;
    double q = rint(x / y);
    return x - q * y;
}

double remquo(double x, double y, int *quo)
{
    double q = rint(x / y);
    *quo = (int)fmod(q, 8.0);
    return x - q * y;
}

int ilogb(double x)
{
    if (x == 0) return FP_ILOGB0;
    if (isnan(x)) return FP_ILOGBNAN;
    if (isinf(x)) return 0x7fffffff;
    int e;
    frexp(x, &e);
    return e - 1;
}

double logb(double x)
{
    if (x == 0) return -INFINITY;
    if (isinf(x)) return INFINITY;
    if (isnan(x)) return x;
    return ilogb(x);
}

double nextafter(double x, double y)
{
    if (isnan(x) || isnan(y)) return x + y;
    if (x == y) return y;
    union { double d; uint64_t u; } v = { x };
    if (x == 0) {
        v.u = 1;
        return y > 0 ? v.d : -v.d;
    }
    if ((x < y) == (x > 0)) v.u++;
    else v.u--;
    return v.d;
}

/* erf: Abramowitz-Stegun 7.1.26 refined with a series near zero */
double erf(double x)
{
    if (isnan(x)) return x;
    double ax = fabs(x);
    if (ax < 0.5) {
        double x2 = x * x, term = x, sum = x;
        for (int n = 1; n < 30; n++) {
            term *= -x2 / n;
            double add = term / (2 * n + 1);
            sum += add;
            if (fabs(add) < 1e-17 * fabs(sum)) break;
        }
        return sum * 1.1283791670955126;
    }
    double r = 1 - erfc(ax);
    return x < 0 ? -r : r;
}

/* erfc: continued fraction for large x, 1 - erf for small */
double erfc(double x)
{
    if (isnan(x)) return x;
    if (x < 0.5) return 1 - erf(x);
    if (x > 27) return 0;
    double f = 0;
    for (int n = 60; n >= 1; n--)
        f = n / 2.0 / (x + f);
    return exp(-x * x) / (x + f) * 0.5641895835477563;
}

/* Lanczos approximation (g = 7, n = 9) */
static const double lanczos[9] = {
    0.99999999999980993, 676.5203681218851, -1259.1392167224028,
    771.32342877765313, -176.61502916214059, 12.507343278686905,
    -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7,
};

double tgamma(double x)
{
    if (isnan(x)) return x;
    if (x == floor(x) && x <= 0) return NAN;
    if (x < 0.5)
        return M_PI / (sin(M_PI * x) * tgamma(1 - x));
    x -= 1;
    double a = lanczos[0], t = x + 7.5;
    for (int i = 1; i < 9; i++)
        a += lanczos[i] / (x + i);
    return sqrt(2 * M_PI) * pow(t, x + 0.5) * exp(-t) * a;
}

double lgamma(double x)
{
    if (isnan(x)) return x;
    if (x == floor(x) && x <= 0) return INFINITY;
    if (x < 0.5)
        return log(M_PI / fabs(sin(M_PI * x))) - lgamma(1 - x);
    x -= 1;
    double a = lanczos[0], t = x + 7.5;
    for (int i = 1; i < 9; i++)
        a += lanczos[i] / (x + i);
    return 0.5 * log(2 * M_PI) + (x + 0.5) * log(t) - t + log(a);
}

/* ---- float and long double variants ---- */
#define V1(name) \
    float name##f(float x) { return (float)name(x); } \
    long double name##l(long double x) { return name((double)x); }
#define V2(name) \
    float name##f(float x, float y) { return (float)name(x, y); } \
    long double name##l(long double x, long double y) { return name((double)x, (double)y); }

V1(floor) V1(ceil) V1(trunc) V1(round) V1(rint) V1(nearbyint)
V1(cbrt) V1(exp) V1(exp2) V1(expm1) V1(log) V1(log2) V1(log10) V1(log1p) V1(logb)
V1(sin) V1(cos) V1(tan) V1(asin) V1(acos) V1(atan) V1(sinh) V1(cosh) V1(tanh)
V1(asinh) V1(acosh) V1(atanh) V1(erf) V1(erfc) V1(tgamma) V1(lgamma)
V2(fmod) V2(remainder) V2(pow) V2(atan2) V2(hypot) V2(fmin) V2(fmax) V2(fdim)
V2(copysign) V2(nextafter)

/* exact in extended precision on the x87 */
float fabsf(float x) { return (float)fabs(x); }
long double fabsl(long double x) { return __signbitl(x) ? -x : x; }
float sqrtf(float x) { return (float)sqrt(x); }
long double sqrtl(long double x) { long double r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }

float fmaf(float x, float y, float z) { return (float)fma(x, y, z); }
long double fmal(long double x, long double y, long double z) { return x * y + z; }
float modff(float x, float *ip) { double i; float r = (float)modf(x, &i); *ip = (float)i; return r; }
long double modfl(long double x, long double *ip) { double i; long double r = modf((double)x, &i); *ip = i; return r; }
float frexpf(float x, int *e) { return (float)frexp(x, e); }
long double frexpl(long double x, int *e) { return frexp((double)x, e); }
float ldexpf(float x, int e) { return (float)ldexp(x, e); }
long double ldexpl(long double x, int e) { return ldexp((double)x, e); }
float scalbnf(float x, int e) { return (float)ldexp(x, e); }
long double scalbnl(long double x, int e) { return ldexp((double)x, e); }
int   ilogbf(float x) { return ilogb(x); }
long  lrintf(float x) { return lrint(x); }
long  lrintl(long double x) { return lrint((double)x); }
long  lroundf(float x) { return lround(x); }
long long llroundf(float x) { return llround(x); }
float nanf(const char *tag) { (void)tag; return NAN; }
long double nanl(const char *tag) { (void)tag; return NAN; }

/* ---- <fenv.h> exception flags (x87 status word) ---- */
int feclearexcept(int e) { (void)e; __asm__ volatile("fnclex"); return 0; }
int fetestexcept(int e)
{
    unsigned short sw;
    __asm__ volatile("fnstsw %0" : "=m"(sw));
    return sw & e & FE_ALL_EXCEPT;
}
int feraiseexcept(int e)
{
    volatile double z = 0;
    if (e & FE_INVALID) z = z / z;
    if (e & FE_DIVBYZERO) z = 1 / z;
    return 0;
}
int fegetenv(fenv_t *env) { __asm__ volatile("fnstenv %0; fldenv %0" : "=m"(*env)); return 0; }
int fesetenv(const fenv_t *env)
{
    if (env == FE_DFL_ENV) {
        __asm__ volatile("fninit");
        return 0;
    }
    __asm__ volatile("fldenv %0" :: "m"(*env));
    return 0;
}
