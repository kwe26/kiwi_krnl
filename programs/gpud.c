/* gpud - user-space Kiwi GPU/DWM driver front end. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <kiwi/kiwi.h>
#include <kiwi/gpu.h>

#define CTL "/run/drv/gpu.ctl"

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
    int fd = open("/dev/gpu0", O_RDWR);
    if (fd < 0) { puts("gpud: no /dev/gpu0"); return 1; }
    if (ioctl(fd, GPU_REGISTER_DRIVER, 0) < 0) {
        puts("gpud: cannot register GPU driver");
        return 1;
    }
    struct kiwi_gpu_info info; memset(&info, 0, sizeof info);
    if (ioctl(fd, GPU_GET_INFO, &info) == 0) {
        printf("gpud: %s backend=%s hardware_accel=%u dwm=%u vendor=%x device=%x\n",
               info.name, info.backend_name, info.hardware_accel, info.dwm, info.vendor_id, info.device_id);
    }
    for (;;) {
        const char *cmd = control();
        if (cmd && !strcmp(cmd, "stop")) puts("gpud: GPU driver cannot be stopped");
        if (cmd && !strcmp(cmd, "crash")) { puts("gpud: crash requested"); fflush(stdout); *(volatile int *)0 = 0; }
        ioctl(fd, GPU_FLUSH, 0);
        kiwi_sleep_ms(50);
    }
    close(fd);
    return 0;
}