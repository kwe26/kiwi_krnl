/* netd - user-space network driver using kernel /dev/net0 raw e1000. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <kiwi/kiwi.h>
#include <kiwi/net.h>

#define CTL "/run/drv/network.ctl"

static const char *control(void)
{
    static char cmd[32]; int fd = open(CTL, O_RDONLY); if (fd < 0) return 0;
    ssize_t n = read(fd, cmd, sizeof cmd - 1); close(fd); unlink(CTL);
    if (n <= 0) return 0;
    cmd[n] = 0; cmd[strcspn(cmd, "\r\n \t")] = 0; return cmd;
}

int main(void)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    int fd = open("/dev/net0", O_RDWR);
    if (fd < 0) { puts("netd: no /dev/net0"); }
    else {
        struct kiwi_net_info n; memset(&n, 0, sizeof n);
        if (ioctl(fd, NET_GET_INFO, &n) == 0) {
            printf("netd: %s hardware=%u link=%u mtu=%u mac=%02x:%02x:%02x:%02x:%02x:%02x\n",
                   n.driver, n.hardware, n.link_up, n.mtu, n.mac.byte[0], n.mac.byte[1], n.mac.byte[2],
                   n.mac.byte[3], n.mac.byte[4], n.mac.byte[5]);
            mkdir("/run/net", 0755);
            FILE *nf = fopen("/run/net/info", "w");
            if (nf) {
                fprintf(nf, "driver=%s\nhardware=%u\nlink=%u\nmtu=%u\nmac=%02x:%02x:%02x:%02x:%02x:%02x\n",
                        n.driver, n.hardware, n.link_up, n.mtu,
                        n.mac.byte[0], n.mac.byte[1], n.mac.byte[2],
                        n.mac.byte[3], n.mac.byte[4], n.mac.byte[5]);
                fclose(nf);
            }
        }
    }
    for (;;) {
        const char *cmd = control();
        if (cmd && !strcmp(cmd, "stop")) break;
        if (cmd && !strcmp(cmd, "crash")) { puts("netd: crash requested"); fflush(stdout); *(volatile int *)0 = 0; }
        kiwi_sleep_ms(100);
    }
    if (fd >= 0) close(fd);
    return 0;
}