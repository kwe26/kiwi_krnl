/* <assert.h> - may be included more than once with different NDEBUG */
#include <sys/cdefs.h>
#undef assert
#ifndef _ASSERT_H
#define _ASSERT_H
__BEGIN_DECLS
void __kiwi_assert_fail(const char *expr, const char *file, int line, const char *fn)
    __noreturn;
__END_DECLS
#if !defined(__cplusplus) && !defined(static_assert)
# define static_assert _Static_assert
#endif
#endif
#ifdef NDEBUG
# define assert(e) ((void)0)
#else
# define assert(e) ((e) ? (void)0 : __kiwi_assert_fail(#e, __FILE__, __LINE__, __func__))
#endif
