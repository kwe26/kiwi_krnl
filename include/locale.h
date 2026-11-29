#ifndef _LOCALE_H
#define _LOCALE_H
#include <sys/cdefs.h>
#include <stddef.h>
/* Kiwi has one locale, "C" (also accepted as "POSIX" and "C.UTF-8"). */
#define LC_CTYPE    0
#define LC_NUMERIC  1
#define LC_TIME     2
#define LC_COLLATE  3
#define LC_MONETARY 4
#define LC_MESSAGES 5
#define LC_ALL      6
struct lconv {
    char *decimal_point, *thousands_sep, *grouping;
    char *int_curr_symbol, *currency_symbol, *mon_decimal_point;
    char *mon_thousands_sep, *mon_grouping, *positive_sign, *negative_sign;
    char int_frac_digits, frac_digits, p_cs_precedes, p_sep_by_space;
    char n_cs_precedes, n_sep_by_space, p_sign_posn, n_sign_posn;
};
__BEGIN_DECLS
char         *setlocale(int category, const char *locale);
struct lconv *localeconv(void);
__END_DECLS
#endif
