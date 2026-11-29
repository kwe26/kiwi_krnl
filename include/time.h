#ifndef _TIME_H
#define _TIME_H
#include <sys/cdefs.h>
#include <sys/types.h>

#define CLOCK_REALTIME           0
#define CLOCK_MONOTONIC          1
#define CLOCK_PROCESS_CPUTIME_ID 2
#define CLOCKS_PER_SEC           1000L
#define TIME_UTC                 1

#ifndef _KIWI_TIMESPEC
#define _KIWI_TIMESPEC
struct timespec { time_t tv_sec; long tv_nsec; };
#endif
struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year;
    int tm_wday, tm_yday, tm_isdst;
    long tm_gmtoff;
    const char *tm_zone;
};

__BEGIN_DECLS
extern char *tzname[2];
extern long timezone;
extern int daylight;
time_t     time(time_t *t);
clock_t    clock(void);
double     difftime(time_t a, time_t b);
int        clock_gettime(clockid_t id, struct timespec *ts);
int        clock_getres(clockid_t id, struct timespec *ts);
int        timespec_get(struct timespec *ts, int base);
int        nanosleep(const struct timespec *req, struct timespec *rem);
struct tm *gmtime_r(const time_t *t, struct tm *tm);
struct tm *localtime_r(const time_t *t, struct tm *tm);
struct tm *gmtime(const time_t *t);
struct tm *localtime(const time_t *t);
time_t     mktime(struct tm *tm);
time_t     timegm(struct tm *tm);
size_t     strftime(char *s, size_t n, const char *fmt, const struct tm *tm);
char      *strptime(const char *s, const char *fmt, struct tm *tm);
char      *asctime(const struct tm *tm);
char      *asctime_r(const struct tm *tm, char *buf);
char      *ctime(const time_t *t);
char      *ctime_r(const time_t *t, char *buf);
void       tzset(void);
__END_DECLS
#endif
