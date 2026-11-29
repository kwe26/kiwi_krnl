/*
 * 64-bit division helpers that gcc-compiled code calls on i386.  They are
 * normally in libgcc; libc carries its own copies so that programs linked
 * by TinyCC (which has no libgcc) can use libc.a.  Shift-and-subtract
 * only: no 64-bit '/' or '%' here, or gcc would call us recursively.
 */
#include <stdint.h>

uint64_t __udivmoddi4(uint64_t n, uint64_t d, uint64_t *rem)
{
    uint64_t q = 0, r = 0;
    if (d == 0) {
        volatile int zero = 0;
        return (uint64_t)(1 / zero);            /* divide error, like hardware */
    }
    if ((d >> 32) == 0 && (n >> 32) == 0) {
        uint32_t nn = (uint32_t)n, dd = (uint32_t)d;
        if (rem)
            *rem = nn % dd;
        return nn / dd;
    }
    for (int i = 63; i >= 0; i--) {
        r = r << 1 | (n >> i & 1);
        if (r >= d) {
            r -= d;
            q |= (uint64_t)1 << i;
        }
    }
    if (rem)
        *rem = r;
    return q;
}

int64_t __divmoddi4(int64_t a, int64_t b, int64_t *rem)
{
    int neg_q = (a < 0) != (b < 0), neg_r = a < 0;
    uint64_t ua = a < 0 ? -(uint64_t)a : (uint64_t)a;
    uint64_t ub = b < 0 ? -(uint64_t)b : (uint64_t)b;
    uint64_t r;
    uint64_t q = __udivmoddi4(ua, ub, &r);
    if (rem)
        *rem = neg_r ? -(int64_t)r : (int64_t)r;
    return neg_q ? -(int64_t)q : (int64_t)q;
}
