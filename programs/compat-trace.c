/* compat-trace - live Linux -> Kiwi syscall translation debugger. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <kiwi/compat.h>

int main(int argc, char **argv)
{
    int fd = open("/dev/compat", O_RDONLY);
    if (fd < 0) { perror("compat-trace: /dev/compat"); return 1; }
    if (argc > 1 && !strcmp(argv[1], "--clear")) ioctl(fd, COMPAT_TRACE_CLEAR, 0);
    printf("compat-trace: Linux syscall -> Kiwi syscall (live; Ctrl-C stops)\n");
    printf("SEQ PID LINUX(args) -> KIWI RESULT\n");
    struct kiwi_compat_trace e;
    for (;;) {
        ssize_t n = read(fd, &e, sizeof e);
        if (n == (ssize_t)sizeof e) {
            printf("%u %d %s(%u,%u,%u) -> %s(%u) = %d\n",
                   e.sequence, e.pid, e.linux_name, e.arg0, e.arg1, e.arg2, e.kiwi_name, e.kiwi_nr, e.result);
            fflush(stdout);
        } else {
            usleep(50000);
        }
    }
}