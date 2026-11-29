/*
 * zramd - an example user-space driver: watches free memory and asks the
 * kernel to compress every idle page when it runs low.
 *
 * Started by `drv start zramd` (or at boot, see /etc/drivers/zramd.conf).
 * Output goes to the kernel log.  Like every Kiwi driver it reads
 * /run/drv/zramd.ctl: "stop" ends it cleanly, "crash" (from crashdrv)
 * makes it fault on purpose so failure handling can be tested.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <kiwi/kiwi.h>

#define CTL "/run/drv/zramd.ctl"

static const char *control(void)
{
    static char cmd[32];
    int fd = open(CTL, O_RDONLY);
    if (fd < 0)
        return 0;
    ssize_t n = read(fd, cmd, sizeof cmd - 1);
    close(fd);
    unlink(CTL);
    if (n <= 0)
        return 0;
    cmd[n] = 0;
    cmd[strcspn(cmd, "\r\n ")] = 0;
    return cmd;
}

int main(int argc, char **argv)
{
    int low_pct = argc > 1 ? atoi(argv[1]) : 15;      /* act below this % free */
    struct kiwi_kzstat z;
    setvbuf(stdout, 0, _IOLBF, 0);
    kz_stat(&z);
    printf("zramd: watching memory (%u MB RAM), compressing below %d%% free\n",
           z.total_frames / 256, low_pct);
    uint32_t last_check = 0;
    for (;;) {
        const char *cmd = control();
        if (cmd && !strcmp(cmd, "stop")) {
            printf("zramd: stopping\n");
            return 0;
        }
        if (cmd && !strcmp(cmd, "crash")) {
            printf("zramd: crash requested, faulting on purpose\n");
            fflush(stdout);
            *(volatile int *)0 = 0;         /* a null-pointer write, like a real bug */
        }
        uint32_t now = kiwi_uptime_ms();
        if (now - last_check >= 2000) {
            last_check = now;
            kz_stat(&z);
            if (z.free_frames * 100 < z.total_frames * (uint32_t)low_pct && z.user_resident) {
                int n = kz_ctl(KZ_COMPRESS_ALL, 0);
                kz_stat(&z);
                printf("zramd: low memory, compressed %d idle pages (%u KB free now)\n",
                       n, z.free_frames * 4);
            }
        }
        kiwi_sleep_ms(250);
    }
}
