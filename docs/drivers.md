# Drivers

Kiwi drivers run in user space. A driver is an ordinary program, described
by a file in `/etc/drivers/`, that runs in its own process group with its
output going to the kernel log. If a driver crashes, only that process
dies. The kernel logs the fault, and the rest of the system carries on.

```
root@kiwi:~# drv
NAME         TYPE      STATE     PID  DESCRIPTION
zramd        memory    running      3  Memory pressure helper: compresses idle pages when RAM runs low
root@kiwi:~# crashdrv zramd
zramd: crash requested, faulting on purpose
zramd[3]: segmentation fault at 0 (eip=400001f7 err=7)
crashdrv: zramd (pid 3) has been crashed; see dmesg
root@kiwi:~# drv start zramd
zramd: started, pid 11
```

## Commands

| command | does |
|---------|------|
| `drv` / `drv list` | Lists every driver with its type, state and pid. |
| `drv start NAME` | Starts it in a new process group, with stdout and stderr going to `/dev/kmsg`. |
| `drv stop NAME` | Asks it to stop. If it is still running after 1.5 s, it is killed. |
| `drv restart NAME`, `drv status NAME` | Restart it, or show its configuration and state. |
| `crashdrv NAME` | Debugging: makes the driver fail on purpose (see below). |

On the desktop, the **Drivers** app (an icon, or right-click the desktop
and choose *Drivers...*) lists the same information. It has Start, Stop
and Crash buttons.

## Built-in drivers

- **`network` (`/bin/netd`)** uses `/dev/net0`, a minimal Kiwi **e1000 PCI** driver. It prints link/MAC status. `/dev/net0` reads and writes raw Ethernet frames; `NET_GET_INFO`, `NET_GET_STATS`, `NET_SET_MAC`, `NET_FLUSH`, and `NET_LINK_UP` are in `<kiwi/net.h>`. QEMU `-nic user,model=e1000` is used by `make run`. This is not a full IP/TCP network stack.
- **`compat` (`/bin/compatd`)** is the user-space Linux syscall translation driver. It autostarts; **stopping or removing it disables Linux translation**. Native Kiwi binaries are unaffected. The shell automatically distinguishes Kiwi ELF32 from Linux i386 ELF32 and binds Linux apps to `KIWI_COMPAT_LINUX` only while `compatd` runs; no `/bin/compat` wrapper is needed. `/bin/compat-trace` reads `/dev/compat` live and prints each Linux syscall, arguments, translated Kiwi syscall, and result. `/dev/kmsg` also receives `compat[...]` trace lines. Windows PE/WOW64, dynamic Linux ELF, x86-64 execution, and full Linux semantics are not supported.
- **`gpu` (`/bin/gpud`)** is the user-space GPU/DWM driver and `/dev/gpu0` is its kernel device. `GPU_GET_INFO`, `GPU_GET_STATS`, `GPU_BLUR`, `GPU_FILL`, `GPU_FLUSH`, and `GPU_SET_MODE` are in `<kiwi/gpu.h>`. `gfx` uses `/dev/gpu0`, `GPU_FILL`, `GPU_ROUND_BLEND`, `GPU_ROUND_FRAME`, `GPU_BLUR`, and `GPU_ROUND_BLUR`. Modern effects are no-ops when `gpu` is stopped; classic UI is restored. `hardware_accel=0` denotes `kiwi-software-dwm`, not disabled rendering. `hardware_accel=0` is reported unless a hardware backend is actually available. `gpu` autostarts; `drv restart gpu` restarts it.

## Writing a driver

1. Write the program. C or JavaScript both work.
2. Describe it in `rootfs/etc/drivers/NAME.conf`:

   ```
   name=zramd
   description=Memory pressure helper: compresses idle pages when RAM runs low
   exec=/bin/zramd
   type=memory
   autostart=yes        # init starts it at boot, after /etc/rc
   ```

3. Have it check `/run/drv/NAME.ctl` from time to time, a few times a second.
   The file holds one word:

   | request | expected behaviour |
   |---------|--------------------|
   | `stop` | Clean up and exit with status 0. |
   | `crash` | Fail the way a bug would, for example by writing through a null pointer. The point is to test what happens when this driver dies. |

   Delete the file after reading it.

`drv` keeps the pid in `/run/drv/NAME.pid`. If a driver ignores `crash`,
`crashdrv` ends it from outside with signal 11 instead, so its exit status
still looks like a crash.

[programs/zramd.c](../programs/zramd.c) is the example. Every 2 seconds it
checks free memory. Below 15% it asks the kernel to compress all idle pages
(`KZ_COMPRESS_ALL`) and logs what it did.

The library behind `drv`, `crashdrv` and the Drivers app is
[jslib/drv.js](../jslib/drv.js): `list`, `status`, `start`, `stop` and
`crash`.
