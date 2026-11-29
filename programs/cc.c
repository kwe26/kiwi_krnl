/*
 * cc - the GNU-compatible C compiler driver for Kiwi.
 *
 * Installed as /bin/cc, /bin/gcc, /bin/c99 and /bin/ar.  It accepts the
 * usual gcc command line, drops the options that make no difference on
 * Kiwi (-O2, -march=..., -fPIC, -pipe...), rejects the ones Kiwi cannot
 * honour with a clear message (-S, -shared, C++ sources), and runs TinyCC
 * (/bin/tcc), which compiles, assembles and links in one process:
 *
 *   cc -Wall -O2 -o hello hello.c        compile and link
 *   cc -c util.c && cc -o app main.c util.o -lm
 *   cc -E file.c                         preprocess only
 *   cc -run script.c args...             compile in memory and run
 *   ar rcs libfoo.a a.o b.o              build a static library
 *
 * See docs/compiler.md.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <libgen.h>

#define TCC "/bin/tcc"
#define VERSION "0.9.27"

static const char *prog;

static int has_prefix(const char *s, const char *p)
{
    return strncmp(s, p, strlen(p)) == 0;
}

static int ends_with(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && strcmp(s + a - b, suffix) == 0;
}

static int is_cxx_source(const char *s)
{
    static const char *const ext[] = { ".cc", ".cpp", ".cxx", ".c++", ".C", ".hpp", 0 };
    for (int i = 0; ext[i]; i++)
        if (ends_with(s, ext[i]))
            return 1;
    return 0;
}

/* options that only tune code generation or the host toolchain */
static int ignored(const char *a)
{
    static const char *const exact[] = {
        "-pipe", "-m32", "-static", "-ansi", "-pedantic", "-pedantic-errors",
        "-Wl,--gc-sections", "-Wl,-O1", "-Wl,--as-needed", "-Wl,--no-as-needed",
        "-no-pie", "-pie", "-rdynamic", "-s", "-save-temps", 0,
    };
    static const char *const prefix[] = {
        "-O", "-march=", "-mtune=", "-mcpu=", "-mfpmath=", "-msse", "-mno-",
        "-fPIC", "-fpic", "-fPIE", "-fpie", "-fno-pic", "-fno-pie",
        "-fstack-", "-fno-stack-", "-fomit-frame-pointer", "-fno-omit-frame-pointer",
        "-ffunction-sections", "-fdata-sections", "-flto", "-fno-lto",
        "-fvisibility", "-fno-strict-aliasing", "-fstrict-aliasing", "-fwrapv",
        "-fno-builtin", "-ffreestanding", "-fcf-protection", "-fno-common",
        "-fdiagnostics-", "-fmax-errors", "-ggdb", "-g1", "-g2", "-g3", "-fno-exceptions",
        "-fexceptions", "-fasynchronous-unwind-tables", "-fno-asynchronous-unwind-tables", 0,
    };
    for (int i = 0; exact[i]; i++)
        if (!strcmp(a, exact[i]))
            return 1;
    for (int i = 0; prefix[i]; i++)
        if (has_prefix(a, prefix[i]))
            return 1;
    return 0;
}

static void usage(void)
{
    printf("Usage: %s [options] file...\n"
           "  -o FILE        write output to FILE (default a.out)\n"
           "  -c             compile to an object file, do not link\n"
           "  -E             preprocess only\n"
           "  -I DIR -D N[=V] -U N -include FILE   preprocessor\n"
           "  -L DIR -l LIB  library search path / link library (libLIB.a)\n"
           "  -Wall -Werror -w   warnings\n"
           "  -g             debug info\n"
           "  -run FILE ARGS compile in memory and run (C scripting)\n"
           "  -MD -MF FILE   dependency files\n"
           "Accepted and ignored: -O*, -march=*, -fPIC, -pipe, -m32, -static...\n"
           "Headers: /usr/include   Libraries: /usr/lib   Compiler: TinyCC " VERSION "\n",
           prog);
}

int main(int argc, char **argv)
{
    prog = basename(argv[0]);

    if (!strcmp(prog, "ar")) {
        char **av = calloc((size_t)argc + 2, sizeof *av);
        av[0] = "tcc";
        av[1] = "-ar";
        for (int i = 1; i < argc; i++)
            av[i + 1] = argv[i];
        execv(TCC, av);
        fprintf(stderr, "ar: cannot run %s: %s\n", TCC, strerror(errno));
        return 127;
    }

    char **av = calloc((size_t)argc + 8, sizeof *av);
    int n = 0, inputs = 0, run = 0;
    av[n++] = "tcc";
    if (!strcmp(prog, "c99"))
        av[n++] = "-std=c99";

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (run) {                       /* after -run FILE: program arguments */
            av[n++] = argv[i];
            continue;
        }
        if (!strcmp(a, "--version") || (!strcmp(a, "-v") && argc == 2)) {
            printf("%s (Kiwi TinyCC) " VERSION "\n"
                   "Target: i386-kiwi (static ELF, base 0x40000000)\n"
                   "This is free software; see /usr/share/doc or docs/compiler.md.\n", prog);
            return 0;
        }
        if (!strcmp(a, "--help") || !strcmp(a, "-help")) {
            usage();
            return 0;
        }
        if (!strcmp(a, "-dumpmachine")) { puts("i386-kiwi"); return 0; }
        if (!strcmp(a, "-dumpversion")) { puts(VERSION); return 0; }
        if (!strcmp(a, "-print-search-dirs")) { av[n++] = argv[i]; continue; }
        if (!strcmp(a, "-S")) {
            fprintf(stderr, "%s: -S is not supported: TinyCC writes machine code directly.\n"
                    "  Use -c to get an object file.\n", prog);
            return 1;
        }
        if (!strcmp(a, "-shared") || !strcmp(a, "-fPIC-shared")) {
            fprintf(stderr, "%s: Kiwi has no dynamic loader; build a static library with ar.\n", prog);
            return 1;
        }
        if (!strcmp(a, "-pthread") || !strcmp(a, "-lpthread")) {
            fprintf(stderr, "%s: Kiwi has no threads (-pthread)\n", prog);
            return 1;
        }
        if (!strcmp(a, "-x") && i + 1 < argc && strstr(argv[i + 1], "c++")) {
            fprintf(stderr, "%s: no C++ compiler inside Kiwi; C++ programs are built on the "
                    "host with g++ (programs/*.cpp, tools/kiwi-c++).\n", prog);
            return 1;
        }
        if (!strcmp(a, "-lm") || !strcmp(a, "-lc") || !strcmp(a, "-lrt") || !strcmp(a, "-ldl"))
            continue;                    /* all of these live in libc.a */
        if (ignored(a))
            continue;
        if (!strcmp(a, "-run")) {
            av[n++] = "-run";
            run = 1;
            continue;
        }
        if (a[0] != '-') {
            if (is_cxx_source(a)) {
                fprintf(stderr, "%s: %s: no C++ compiler inside Kiwi; C++ programs are built "
                        "on the host with g++ (see docs/cpp.md).\n", prog, a);
                return 1;
            }
            inputs++;
        }
        /* options with a separate argument pass through together */
        av[n++] = argv[i];
    }
    if (!inputs && !run) {
        fprintf(stderr, "%s: no input files\n", prog);
        return 1;
    }
    av[n] = 0;
    execv(TCC, av);
    fprintf(stderr, "%s: cannot run %s: %s\n", prog, TCC, strerror(errno));
    return 127;
}
