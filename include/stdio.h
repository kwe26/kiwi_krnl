#ifndef _STDIO_H
#define _STDIO_H
#include <sys/cdefs.h>
#include <stddef.h>
#include <stdarg.h>
#include <sys/types.h>

#define EOF      (-1)
#define BUFSIZ   1024
#define FILENAME_MAX 256
#define FOPEN_MAX 16
#define L_tmpnam 32
#define TMP_MAX  10000
#define P_tmpdir "/tmp"
#ifndef SEEK_SET
# define SEEK_SET 0
# define SEEK_CUR 1
# define SEEK_END 2
#endif
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2

typedef struct _kiwi_file FILE;
typedef long long fpos_t;

__BEGIN_DECLS
extern FILE *stdin, *stdout, *stderr;
#define stdin  stdin
#define stdout stdout
#define stderr stderr

/* formatted output (%d %i %u %o %x %X %c %s %p %f %e %g %a %n %%, flags
   "-+ #0", width/precision incl. '*', length hh h l ll j z t L) */
int    printf(const char *fmt, ...) __printflike(1, 2);
int    fprintf(FILE *f, const char *fmt, ...) __printflike(2, 3);
int    dprintf(int fd, const char *fmt, ...) __printflike(2, 3);
int    sprintf(char *buf, const char *fmt, ...) __printflike(2, 3);
int    snprintf(char *buf, size_t n, const char *fmt, ...) __printflike(3, 4);
int    asprintf(char **out, const char *fmt, ...) __printflike(2, 3);
int    vprintf(const char *fmt, va_list ap);
int    vfprintf(FILE *f, const char *fmt, va_list ap);
int    vdprintf(int fd, const char *fmt, va_list ap);
int    vsprintf(char *buf, const char *fmt, va_list ap);
int    vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int    vasprintf(char **out, const char *fmt, va_list ap);

/* formatted input */
int    scanf(const char *fmt, ...) __scanflike(1, 2);
int    fscanf(FILE *f, const char *fmt, ...) __scanflike(2, 3);
int    sscanf(const char *s, const char *fmt, ...) __scanflike(2, 3);
int    vscanf(const char *fmt, va_list ap);
int    vfscanf(FILE *f, const char *fmt, va_list ap);
int    vsscanf(const char *s, const char *fmt, va_list ap);

/* characters and lines */
int    fputc(int c, FILE *f);
int    putc(int c, FILE *f);
int    putchar(int c);
int    fputs(const char *s, FILE *f);
int    puts(const char *s);
int    fgetc(FILE *f);
int    getc(FILE *f);
int    getchar(void);
int    ungetc(int c, FILE *f);
char  *fgets(char *s, int n, FILE *f);
ssize_t getline(char **line, size_t *cap, FILE *f);
ssize_t getdelim(char **line, size_t *cap, int delim, FILE *f);
size_t fread(void *p, size_t sz, size_t n, FILE *f);
size_t fwrite(const void *p, size_t sz, size_t n, FILE *f);
int    putc_unlocked(int c, FILE *f);
int    getc_unlocked(FILE *f);
int    putchar_unlocked(int c);
int    getchar_unlocked(void);

/* streams */
FILE  *fopen(const char *path, const char *mode);
FILE  *fdopen(int fd, const char *mode);
FILE  *freopen(const char *path, const char *mode, FILE *f);
FILE  *tmpfile(void);
char  *tmpnam(char *buf);
int    fclose(FILE *f);
int    fflush(FILE *f);
int    setvbuf(FILE *f, char *buf, int mode, size_t size);
void   setbuf(FILE *f, char *buf);
void   setlinebuf(FILE *f);
int    fseek(FILE *f, long off, int whence);
int    fseeko(FILE *f, off_t off, int whence);
long   ftell(FILE *f);
off_t  ftello(FILE *f);
void   rewind(FILE *f);
int    fgetpos(FILE *f, fpos_t *pos);
int    fsetpos(FILE *f, const fpos_t *pos);
int    feof(FILE *f);
int    ferror(FILE *f);
void   clearerr(FILE *f);
int    fileno(FILE *f);
void   flockfile(FILE *f);
void   funlockfile(FILE *f);

/* processes: popen runs "kbash -c CMD" with a pipe to or from it */
FILE  *popen(const char *cmd, const char *mode);
int    pclose(FILE *f);

/* files and errors */
void   perror(const char *s);
int    remove(const char *path);
int    rename(const char *a, const char *b);
__END_DECLS
#endif
