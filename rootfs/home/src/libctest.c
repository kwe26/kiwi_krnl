/* libctest.c - exercises a wide slice of Kiwi's libc.
 *     cc -Wall -O2 -o libctest libctest.c -lm && ./libctest
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdbool.h>
#include <setjmp.h>
#include <signal.h>
#include <unistd.h>
#include <getopt.h>
#include <libgen.h>
#include <fnmatch.h>
#include <wchar.h>
#include <sys/stat.h>
#include <kiwi/kiwi.h>

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static jmp_buf jb;
static volatile int got_signal;
static void on_usr1(int sig) { got_signal = sig; }

int main(void)
{
    char buf[256];

    puts("strings...");
    CHECK(strlen("kiwi") == 4);
    CHECK(strcmp("abc", "abd") < 0);
    CHECK(strcasecmp("HeLLo", "hello") == 0);
    snprintf(buf, sizeof buf, "%s-%d-%05.2f-%x-%-4s|", "a", 42, 3.14159, 255, "z");
    CHECK(strcmp(buf, "a-42-03.14-ff-z   |") == 0);
    char *save, tok[] = "a,b,,c";
    CHECK(strcmp(strtok_r(tok, ",", &save), "a") == 0);
    CHECK(strstr("compressed memory", "mem") != NULL);
    char *dup = strdup("Kiwi");
    CHECK(dup && toupper((unsigned char)dup[1]) == 'I');
    free(dup);

    puts("numbers...");
    CHECK(strtol("-0x1f", NULL, 16) == -31);
    CHECK(strtoull("18446744073709551615", NULL, 10) == ULLONG_MAX);
    CHECK(atoi("  123abc") == 123);
    long long big = 1234567890123LL;
    CHECK(big / 1000 == 1234567890LL && big % 1000 == 123);
    snprintf(buf, sizeof buf, "%" PRId64 " %" PRIu32, (int64_t)-5, (uint32_t)7);
    CHECK(strcmp(buf, "-5 7") == 0);
    CHECK(fabs(sqrt(2.0) - 1.41421356) < 1e-6);
    CHECK(fabs(sin(M_PI / 2) - 1) < 1e-9);
    CHECK(fabs(pow(2, 10) - 1024) < 1e-9);
    CHECK(isnan(NAN) && isinf(INFINITY));
    CHECK(fabs(tgamma(5.0) - 24) < 1e-9);

    puts("scanf...");
    int a = 0, b = 0;
    char word[16];
    double d = 0;
    CHECK(sscanf("12 0x1f kiwi 2.5", "%d %i %15s %lf", &a, &b, word, &d) == 4);
    CHECK(a == 12 && b == 31 && !strcmp(word, "kiwi") && d == 2.5);

    puts("memory and sorting...");
    int v[] = { 5, 3, 9, 1, 7 };
    qsort(v, 5, sizeof v[0], cmp_int);
    CHECK(v[0] == 1 && v[4] == 9);
    int key = 7;
    CHECK(bsearch(&key, v, 5, sizeof v[0], cmp_int) == &v[3]);
    void *p = NULL;
    CHECK(posix_memalign(&p, 64, 100) == 0 && ((uintptr_t)p & 63) == 0);
    free(p);
    char *big_block = calloc(1, 1 << 20);
    CHECK(big_block && big_block[12345] == 0);
    free(big_block);

    puts("files...");
    FILE *f = fopen("/tmp/libctest.txt", "w+");
    CHECK(f != NULL);
    fprintf(f, "line one\nline two\n");
    rewind(f);
    char *line = NULL;
    size_t cap = 0;
    CHECK(getline(&line, &cap, f) == 9 && !strcmp(line, "line one\n"));
    CHECK(ungetc('X', f) == 'X' && fgetc(f) == 'X');
    free(line);
    fclose(f);
    struct stat st;
    CHECK(stat("/tmp/libctest.txt", &st) == 0 && st.st_size == 18);
    CHECK(unlink("/tmp/libctest.txt") == 0);
    CHECK(fopen("/nonexistent", "r") == NULL && errno == ENOENT);

    puts("time...");
    struct tm tm = { 0 };
    tm.tm_year = 124; tm.tm_mon = 1; tm.tm_mday = 29;
    time_t t = mktime(&tm);
    strftime(buf, sizeof buf, "%Y-%m-%d %a %j", gmtime(&t));
    CHECK(strcmp(buf, "2024-02-29 Thu 060") == 0);
    CHECK(time(NULL) > 1600000000);

    puts("environment, getopt, paths...");
    setenv("KIWI_TEST", "yes", 1);
    CHECK(getenv("KIWI_TEST") && !strcmp(getenv("KIWI_TEST"), "yes"));
    char *args[] = { "prog", "-v", "-n", "5", "file", NULL };
    int opt, verbose = 0, num = 0;
    optind = 1;
    while ((opt = getopt(5, args, "vn:")) != -1)
        if (opt == 'v') verbose = 1; else if (opt == 'n') num = atoi(optarg);
    CHECK(verbose && num == 5 && optind == 4);
    char path[] = "/usr/include/stdio.h";
    CHECK(!strcmp(basename(path), "stdio.h"));
    CHECK(fnmatch("*.c", "hello.c", 0) == 0 && fnmatch("*.c", "hello.h", 0) != 0);

    puts("control flow and signals...");
    volatile int jumped = 0;
    if (setjmp(jb) == 0) longjmp(jb, 1); else jumped = 1;
    CHECK(jumped);
    signal(SIGUSR1, on_usr1);
    raise(SIGUSR1);
    CHECK(got_signal == SIGUSR1);

    puts("wide characters...");
    wchar_t wc;
    CHECK(mbrtowc(&wc, "\xc3\xa9", 2, NULL) == 2 && wc == 0xe9);

    puts("kiwi...");
    struct kiwi_kzstat z;
    CHECK(kz_stat(&z) == 0 && z.page_size == 4096);
    printf("  %u MB RAM, %u pages compressed in %u KB\n",
           z.total_frames / 256, z.z_pages, z.z_bytes / 1024);

    printf("%d/%d checks passed%s\n", checks - failures, checks, failures ? "" : " - all good");
    return failures != 0;
}
