#ifndef _STDARG_H
#define _STDARG_H
/* i386: arguments live on the stack; gcc's __builtin_va_list is a char *,
   so both representations below are ABI compatible. */
#if defined(__TINYC__)
typedef char *va_list;
#define __va_size(t)   ((sizeof(t) + 3) & ~3)
#define va_start(ap, last) ((ap) = (char *)&(last) + __va_size(last))
#define va_arg(ap, t)  (*(t *)(((ap) += __va_size(t)) - __va_size(t)))
#define va_copy(d, s)  ((d) = (s))
#define va_end(ap)     ((void)0)
#else
typedef __builtin_va_list va_list;
#define va_start(v, l) __builtin_va_start(v, l)
#define va_end(v)      __builtin_va_end(v)
#define va_arg(v, t)   __builtin_va_arg(v, t)
#define va_copy(d, s)  __builtin_va_copy(d, s)
#endif
#define __va_copy(d, s) va_copy(d, s)
typedef va_list __gnuc_va_list;
#endif
