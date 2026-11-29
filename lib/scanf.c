/* scanf family: %d %i %u %o %x %X %c %s %[set] %f %e %g %p %n %%,
   assignment suppression '*', field widths, length modifiers hh h l ll j z t L */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

struct src {
    const char *s;      /* string source, or */
    FILE *f;            /* stream source */
    int count;          /* characters consumed */
};

static int get(struct src *in)
{
    int c;
    if (in->f)
        c = fgetc(in->f);
    else
        c = *in->s ? (unsigned char)*in->s++ : EOF;
    if (c != EOF)
        in->count++;
    return c;
}

static void unget(struct src *in, int c)
{
    if (c == EOF)
        return;
    in->count--;
    if (in->f)
        ungetc(c, in->f);
    else
        in->s--;
}

static int vscan(struct src *in, const char *fmt, va_list ap)
{
    int assigned = 0, c;
    for (; *fmt; fmt++) {
        if (isspace((unsigned char)*fmt)) {
            while ((c = get(in)) != EOF && isspace(c))
                ;
            unget(in, c);
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            if (*fmt == '%')
                fmt++;
            c = get(in);
            if (c != (unsigned char)*fmt) {
                unget(in, c);
                return c == EOF && !assigned ? EOF : assigned;
            }
            continue;
        }
        fmt++;
        int skip = 0, width = 0, lng = 0, half = 0;
        if (*fmt == '*') { skip = 1; fmt++; }
        while (isdigit((unsigned char)*fmt))
            width = width * 10 + (*fmt++ - '0');
        for (;; fmt++) {
            if (*fmt == 'l') lng++;
            else if (*fmt == 'h') half++;
            else if (*fmt == 'j' || *fmt == 'q' || *fmt == 'L') lng = 2;
            else if (*fmt == 'z' || *fmt == 't') ;
            else break;
        }
        char conv = *fmt;
        if (!conv)
            break;
        if (conv == 'n') {
            if (!skip) *va_arg(ap, int *) = in->count;
            continue;
        }
        if (conv != 'c' && conv != '[') {
            while ((c = get(in)) != EOF && isspace(c))
                ;
            unget(in, c);
        }
        if (!width)
            width = conv == 'c' ? 1 : 0x7fffffff;

        if (conv == 'c' || conv == 's' || conv == '[') {
            unsigned char set[256];
            int invert = 0;
            if (conv == '[') {
                fmt++;
                if (*fmt == '^') { invert = 1; fmt++; }
                memset(set, 0, sizeof set);
                if (*fmt == ']') { set[']'] = 1; fmt++; }
                for (; *fmt && *fmt != ']'; fmt++) {
                    if (fmt[1] == '-' && fmt[2] && fmt[2] != ']') {
                        for (int k = (unsigned char)fmt[0]; k <= (unsigned char)fmt[2]; k++)
                            set[k] = 1;
                        fmt += 2;
                    } else {
                        set[(unsigned char)*fmt] = 1;
                    }
                }
            }
            char *out = skip ? 0 : va_arg(ap, char *);
            int n = 0;
            while (n < width && (c = get(in)) != EOF) {
                if (conv == 's' && isspace(c)) { unget(in, c); break; }
                if (conv == '[' && !(set[c] ^ invert)) { unget(in, c); break; }
                if (out) out[n] = (char)c;
                n++;
            }
            if (!n)
                return assigned ? assigned : EOF;
            if (out && conv != 'c') out[n] = 0;
            if (!skip) assigned++;
            continue;
        }

        /* numbers: collect the text, then convert */
        char buf[128];
        int n = 0;
        int isfloat = conv == 'f' || conv == 'e' || conv == 'g' || conv == 'E' ||
                      conv == 'G' || conv == 'a' || conv == 'F';
        int base = conv == 'd' || conv == 'u' ? 10 : conv == 'o' ? 8 :
                   conv == 'x' || conv == 'X' || conv == 'p' ? 16 : 0;
        int lim = width < (int)sizeof buf - 1 ? width : (int)sizeof buf - 1;
#define TAKE() (buf[n++] = (char)c, c = n < lim ? get(in) : EOF)
        c = get(in);
        if (c == '+' || c == '-')
            TAKE();
        if (isfloat) {
            while (c != EOF && (isdigit(c) || c == '.' || strchr("eExXpPinfatyINFATY", c) ||
                   ((c == '+' || c == '-') && n && strchr("eEpP", buf[n - 1])) ||
                   (isxdigit(c) && n && memchr(buf, 'x', (size_t)n))))
                TAKE();
        } else {
            if ((base == 0 || base == 16) && c == '0') {
                TAKE();
                if ((c | 32) == 'x') { TAKE(); base = 16; }
                else if (!base) base = 8;
            }
            if (!base)
                base = 10;
            while (c != EOF && (isdigit(c) ? c - '0' < base : base == 16 && isxdigit(c)))
                TAKE();
        }
#undef TAKE
        unget(in, c);
        buf[n] = 0;
        if (!n)
            return assigned ? assigned : (c == EOF ? EOF : 0);
        char *end;
        if (isfloat) {
            double v = strtod(buf, &end);
            if (end == buf)
                return assigned;
            if (!skip) {
                if (lng >= 2) *va_arg(ap, long double *) = v;
                else if (lng == 1) *va_arg(ap, double *) = v;
                else *va_arg(ap, float *) = (float)v;
            }
        } else {
            unsigned long long v;
            if (conv == 'd' || conv == 'i')
                v = (unsigned long long)strtoll(buf, &end, base);
            else
                v = strtoull(buf, &end, base);
            if (end == buf)
                return assigned;
            if (!skip) {
                if (conv == 'p') *va_arg(ap, void **) = (void *)(uintptr_t)v;
                else if (lng >= 2) *va_arg(ap, long long *) = (long long)v;
                else if (half == 1) *va_arg(ap, short *) = (short)v;
                else if (half >= 2) *va_arg(ap, char *) = (char)v;
                else *va_arg(ap, int *) = (int)v;
            }
        }
        if (!skip) assigned++;
    }
    return assigned;
}

int vsscanf(const char *s, const char *fmt, va_list ap)
{
    struct src in = { s, 0, 0 };
    return vscan(&in, fmt, ap);
}

int vfscanf(FILE *f, const char *fmt, va_list ap)
{
    struct src in = { 0, f, 0 };
    return vscan(&in, fmt, ap);
}

int vscanf(const char *fmt, va_list ap) { return vfscanf(stdin, fmt, ap); }

int sscanf(const char *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

int fscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}

int scanf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfscanf(stdin, fmt, ap);
    va_end(ap);
    return r;
}
