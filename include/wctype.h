#ifndef _WCTYPE_H
#define _WCTYPE_H
#include <sys/cdefs.h>
#include <wchar.h>
/* classification of code points; non-ASCII letters count as alpha */
typedef int wctype_t;
typedef int wctrans_t;
__BEGIN_DECLS
int iswalnum(wint_t c);  int iswalpha(wint_t c);  int iswblank(wint_t c);
int iswcntrl(wint_t c);  int iswdigit(wint_t c);  int iswgraph(wint_t c);
int iswlower(wint_t c);  int iswprint(wint_t c);  int iswpunct(wint_t c);
int iswspace(wint_t c);  int iswupper(wint_t c);  int iswxdigit(wint_t c);
wint_t towlower(wint_t c);
wint_t towupper(wint_t c);
wctype_t wctype(const char *name);
int      iswctype(wint_t c, wctype_t t);
__END_DECLS
#endif
