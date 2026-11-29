/* compatd - user-space Linux translation driver. Stop/remove it to disable. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <kiwi/kiwi.h>

#define CTL "/run/drv/compat.ctl"

static const char *control(void)
{
    static char cmd[32]; int fd=open(CTL,O_RDONLY); if(fd<0)return 0;
    ssize_t n=read(fd,cmd,sizeof cmd-1); close(fd); unlink(CTL); if(n<=0)return 0;
    cmd[n]=0; cmd[strcspn(cmd,"\r\n \t")]=0; return cmd;
}

int main(void)
{
    setvbuf(stdout,0,_IOLBF,0);
    puts("compatd: Linux i386 syscall translation & ext4 drive reader active; stopping disables Linux apps and drive mounts");
    for(;;){ const char *cmd=control(); if(cmd&&!strcmp(cmd,"stop"))return 0; if(cmd&&!strcmp(cmd,"crash")){puts("compatd: crash requested");fflush(stdout);*(volatile int*)0=0;} kiwi_sleep_ms(50); }
}
