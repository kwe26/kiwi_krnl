/* time.h / sys/time.h.  Kiwi has no time zones: local time is UTC. */
#include <time.h>
#include <sys/time.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <kiwi/kiwi.h>

static long long boot_ms = -1;

static long long now_ms(void)
{
    if (boot_ms < 0) {
        long long t = kiwi_syscall(SYS_time, 0, 0, 0, 0, 0);
        boot_ms = t * 1000 - kiwi_uptime_ms();
    }
    return boot_ms + kiwi_uptime_ms();
}

time_t time(time_t *t)
{
    time_t v = (time_t)(now_ms() / 1000);
    if (t)
        *t = v;
    return v;
}

clock_t clock(void)
{
    return (clock_t)kiwi_uptime_ms();
}

int gettimeofday(struct timeval *tv, void *tz)
{
    (void)tz;
    long long ms = now_ms();
    tv->tv_sec = (time_t)(ms / 1000);
    tv->tv_usec = (suseconds_t)(ms % 1000) * 1000;
    return 0;
}

int clock_gettime(clockid_t id, struct timespec *ts)
{
    long long ms = id == CLOCK_MONOTONIC ? kiwi_uptime_ms() : now_ms();
    ts->tv_sec = (time_t)(ms / 1000);
    ts->tv_nsec = (long)(ms % 1000) * 1000000;
    return 0;
}

struct tm *gmtime_r(const time_t *t, struct tm *tm)
{
    long long s = *t;
    long long days = s / 86400;
    long rem = (long)(s % 86400);
    if (rem < 0) {
        rem += 86400;
        days--;
    }
    tm->tm_hour = (int)(rem / 3600);
    tm->tm_min = (int)(rem / 60 % 60);
    tm->tm_sec = (int)(rem % 60);
    tm->tm_wday = (int)((days % 7 + 11) % 7);   /* 1970-01-01 was a Thursday */
    /* civil from days (Howard Hinnant) */
    long long z = days + 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    long doe = (long)(z - era * 146097);
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = yoe + era * 400;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1);
    int m = (int)(mp < 10 ? mp + 3 : mp - 9);
    y += m <= 2;
    tm->tm_year = (int)(y - 1900);
    tm->tm_mon = m - 1;
    tm->tm_mday = d;
    static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    tm->tm_yday = cum[m - 1] + d - 1 + (leap && m > 2);
    tm->tm_isdst = 0;
    tm->tm_gmtoff = 0;
    tm->tm_zone = "UTC";
    return tm;
}

struct tm *localtime_r(const time_t *t, struct tm *tm)
{
    return gmtime_r(t, tm);
}

struct tm *gmtime(const time_t *t)
{
    static struct tm tm;
    return gmtime_r(t, &tm);
}

struct tm *localtime(const time_t *t)
{
    return gmtime(t);
}

time_t timegm(struct tm *tm)
{
    /* months out of range move the year (days/hours/... just add up) */
    long long y = tm->tm_year + 1900LL + tm->tm_mon / 12;
    int mon = tm->tm_mon % 12;
    if (mon < 0) {
        mon += 12;
        y--;
    }
    int m = mon + 1;
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = (long)(y - era * 400);
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = era * 146097 + doe - 719468 + tm->tm_mday - 1;
    time_t t = (time_t)(days * 86400 + tm->tm_hour * 3600LL + tm->tm_min * 60LL + tm->tm_sec);
    gmtime_r(&t, tm);       /* normalize the fields, fill wday/yday */
    return t;
}

time_t mktime(struct tm *tm)
{
    return timegm(tm);
}

/* ---- the rest of time.h ---- */
char *tzname[2] = { "UTC", "UTC" };
long timezone;
int daylight;
void tzset(void) { }

double difftime(time_t a, time_t b) { return (double)(a - b); }

int clock_getres(clockid_t id, struct timespec *ts)
{
    (void)id;
    if (ts) {
        ts->tv_sec = 0;
        ts->tv_nsec = 1000000;      /* millisecond clock */
    }
    return 0;
}

int timespec_get(struct timespec *ts, int base)
{
    if (base != TIME_UTC)
        return 0;
    clock_gettime(CLOCK_REALTIME, ts);
    return base;
}

int nanosleep(const struct timespec *req, struct timespec *rem)
{
    long long ms = req->tv_sec * 1000LL + (req->tv_nsec + 999999) / 1000000;
    if (rem)
        rem->tv_sec = rem->tv_nsec = 0;
    return kiwi_sleep_ms((unsigned)ms);
}

int settimeofday(const struct timeval *tv, const struct timezone *tz)
{
    (void)tv; (void)tz;
    return -1;
}

static const char wday_name[7][10] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char mon_name[12][10] = {
    "January", "February", "March", "April", "May", "June", "July",
    "August", "September", "October", "November", "December" };

static int iso_week(const struct tm *tm, int *year)
{
    int wday = (tm->tm_wday + 6) % 7;           /* Monday = 0 */
    int week = (tm->tm_yday - wday + 10) / 7;
    int y = tm->tm_year + 1900;
    if (week < 1) {
        y--;
        int pyday = tm->tm_yday + 365 + ((y % 4 == 0 && y % 100) || y % 400 == 0);
        week = (pyday - wday + 10) / 7;
    } else if (week == 53) {
        int days = 365 + ((y % 4 == 0 && y % 100) || y % 400 == 0);
        if (tm->tm_yday - wday + 3 >= days) { week = 1; y++; }
    }
    if (year) *year = y;
    return week;
}

size_t strftime(char *s, size_t n, const char *fmt, const struct tm *tm)
{
    size_t o = 0;
    char tmp[64];
#define PUT(str) do { const char *_p = (str); while (*_p) { if (o + 1 >= n) return 0; s[o++] = *_p++; } } while (0)
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            if (o + 1 >= n) return 0;
            s[o++] = *fmt;
            continue;
        }
        fmt++;
        if (*fmt == 'E' || *fmt == 'O')
            fmt++;
        int y = tm->tm_year + 1900;
        switch (*fmt) {
        case 'a': snprintf(tmp, sizeof tmp, "%.3s", wday_name[tm->tm_wday % 7]); break;
        case 'A': snprintf(tmp, sizeof tmp, "%s", wday_name[tm->tm_wday % 7]); break;
        case 'b': case 'h': snprintf(tmp, sizeof tmp, "%.3s", mon_name[tm->tm_mon % 12]); break;
        case 'B': snprintf(tmp, sizeof tmp, "%s", mon_name[tm->tm_mon % 12]); break;
        case 'c': strftime(tmp, sizeof tmp, "%a %b %e %H:%M:%S %Y", tm); break;
        case 'C': snprintf(tmp, sizeof tmp, "%02d", y / 100); break;
        case 'd': snprintf(tmp, sizeof tmp, "%02d", tm->tm_mday); break;
        case 'D': strftime(tmp, sizeof tmp, "%m/%d/%y", tm); break;
        case 'e': snprintf(tmp, sizeof tmp, "%2d", tm->tm_mday); break;
        case 'F': strftime(tmp, sizeof tmp, "%Y-%m-%d", tm); break;
        case 'g': { int iy; iso_week(tm, &iy); snprintf(tmp, sizeof tmp, "%02d", iy % 100); break; }
        case 'G': { int iy; iso_week(tm, &iy); snprintf(tmp, sizeof tmp, "%d", iy); break; }
        case 'H': snprintf(tmp, sizeof tmp, "%02d", tm->tm_hour); break;
        case 'I': snprintf(tmp, sizeof tmp, "%02d", tm->tm_hour % 12 ? tm->tm_hour % 12 : 12); break;
        case 'j': snprintf(tmp, sizeof tmp, "%03d", tm->tm_yday + 1); break;
        case 'k': snprintf(tmp, sizeof tmp, "%2d", tm->tm_hour); break;
        case 'l': snprintf(tmp, sizeof tmp, "%2d", tm->tm_hour % 12 ? tm->tm_hour % 12 : 12); break;
        case 'm': snprintf(tmp, sizeof tmp, "%02d", tm->tm_mon + 1); break;
        case 'M': snprintf(tmp, sizeof tmp, "%02d", tm->tm_min); break;
        case 'n': strcpy(tmp, "\n"); break;
        case 'p': strcpy(tmp, tm->tm_hour < 12 ? "AM" : "PM"); break;
        case 'P': strcpy(tmp, tm->tm_hour < 12 ? "am" : "pm"); break;
        case 'r': strftime(tmp, sizeof tmp, "%I:%M:%S %p", tm); break;
        case 'R': strftime(tmp, sizeof tmp, "%H:%M", tm); break;
        case 's': { struct tm c = *tm; snprintf(tmp, sizeof tmp, "%lld", (long long)timegm(&c)); break; }
        case 'S': snprintf(tmp, sizeof tmp, "%02d", tm->tm_sec); break;
        case 't': strcpy(tmp, "\t"); break;
        case 'T': strftime(tmp, sizeof tmp, "%H:%M:%S", tm); break;
        case 'u': snprintf(tmp, sizeof tmp, "%d", tm->tm_wday ? tm->tm_wday : 7); break;
        case 'U': snprintf(tmp, sizeof tmp, "%02d", (tm->tm_yday + 7 - tm->tm_wday) / 7); break;
        case 'V': snprintf(tmp, sizeof tmp, "%02d", iso_week(tm, 0)); break;
        case 'w': snprintf(tmp, sizeof tmp, "%d", tm->tm_wday); break;
        case 'W': snprintf(tmp, sizeof tmp, "%02d", (tm->tm_yday + 7 - (tm->tm_wday + 6) % 7) / 7); break;
        case 'x': strftime(tmp, sizeof tmp, "%m/%d/%y", tm); break;
        case 'X': strftime(tmp, sizeof tmp, "%H:%M:%S", tm); break;
        case 'y': snprintf(tmp, sizeof tmp, "%02d", y % 100); break;
        case 'Y': snprintf(tmp, sizeof tmp, "%d", y); break;
        case 'z': strcpy(tmp, "+0000"); break;
        case 'Z': strcpy(tmp, "UTC"); break;
        case '%': strcpy(tmp, "%"); break;
        case 0: fmt--; tmp[0] = 0; break;
        default: snprintf(tmp, sizeof tmp, "%%%c", *fmt);
        }
        PUT(tmp);
    }
#undef PUT
    if (n)
        s[o] = 0;
    return o;
}

char *asctime_r(const struct tm *tm, char *buf)
{
    /* the classic fixed 26-byte layout: fields are clamped to their widths */
    snprintf(buf, 26, "%.3s %.3s%3u %.2u:%.2u:%.2u %4u\n",
             wday_name[tm->tm_wday % 7], mon_name[tm->tm_mon % 12], (unsigned)tm->tm_mday % 100,
             (unsigned)tm->tm_hour % 100, (unsigned)tm->tm_min % 100, (unsigned)tm->tm_sec % 100,
             (unsigned)(tm->tm_year + 1900) % 10000);
    return buf;
}

char *asctime(const struct tm *tm)
{
    static char buf[32];
    return asctime_r(tm, buf);
}

char *ctime_r(const time_t *t, char *buf)
{
    struct tm tm;
    return asctime_r(localtime_r(t, &tm), buf);
}

char *ctime(const time_t *t)
{
    static char buf[32];
    return ctime_r(t, buf);
}

/* strptime: the common conversions (%Y %m %d %H %M %S %y %j %b %a %e %T %D %F %%) */
static const char *match_name(const char *s, const char (*names)[10], int count, int *out)
{
    for (int i = 0; i < count; i++) {
        size_t full = strlen(names[i]);
        if (!strncasecmp(s, names[i], full)) { *out = i; return s + full; }
        if (!strncasecmp(s, names[i], 3)) { *out = i; return s + 3; }
    }
    return 0;
}

static const char *num(const char *s, int lo, int hi, int digits, int *out)
{
    int v = 0, n = 0, neg = 0;
    if (*s == '-' || *s == '+') neg = *s++ == '-';
    while (n < digits && *s >= '0' && *s <= '9') {
        v = v * 10 + (*s++ - '0');
        n++;
    }
    if (!n) return 0;
    if (neg) v = -v;
    if (v < lo || v > hi) return 0;
    *out = v;
    return s;
}

char *strptime(const char *s, const char *fmt, struct tm *tm)
{
    int v;
    for (; *fmt && s; fmt++) {
        if (isspace((unsigned char)*fmt)) {
            while (isspace((unsigned char)*s)) s++;
            continue;
        }
        if (*fmt != '%') {
            if (*s++ != *fmt) return 0;
            continue;
        }
        fmt++;
        switch (*fmt) {
        case 'Y': if ((s = num(s, -9999, 99999, 5, &v))) tm->tm_year = v - 1900; break;
        case 'y': if ((s = num(s, 0, 99, 2, &v))) tm->tm_year = v < 69 ? v + 100 : v; break;
        case 'm': if ((s = num(s, 1, 12, 2, &v))) tm->tm_mon = v - 1; break;
        case 'd': case 'e':
            while (*s == ' ') s++;
            if ((s = num(s, 1, 31, 2, &v))) tm->tm_mday = v;
            break;
        case 'H': if ((s = num(s, 0, 23, 2, &v))) tm->tm_hour = v; break;
        case 'M': if ((s = num(s, 0, 59, 2, &v))) tm->tm_min = v; break;
        case 'S': if ((s = num(s, 0, 60, 2, &v))) tm->tm_sec = v; break;
        case 'j': if ((s = num(s, 1, 366, 3, &v))) tm->tm_yday = v - 1; break;
        case 'b': case 'B': case 'h': s = match_name(s, mon_name, 12, &tm->tm_mon); break;
        case 'a': case 'A': s = match_name(s, wday_name, 7, &tm->tm_wday); break;
        case 'T': s = strptime(s, "%H:%M:%S", tm); break;
        case 'D': s = strptime(s, "%m/%d/%y", tm); break;
        case 'F': s = strptime(s, "%Y-%m-%d", tm); break;
        case 'R': s = strptime(s, "%H:%M", tm); break;
        case 'n': case 't': while (isspace((unsigned char)*s)) s++; break;
        case '%': if (*s++ != '%') return 0; break;
        default: return 0;
        }
    }
    return (char *)s;
}
