# Linux application compatibility

Kiwi keeps its **user-space compatibility driver**, `compatd`. It is registered as `name=compat`, `exec=/bin/compatd`, and autostarts in `/etc/drivers/compat.conf`. **If the user stops or removes/disables `compatd`, Linux syscall translation is disabled.** Native Kiwi binaries continue to work; Linux apps no longer run. Restore with `drv start compat`.

The shell automatically distinguishes native Kiwi ELF32 from Linux i386 ELF32 and binds the selected process to Linux translation **only while `compatd` is running**. No `/bin/compat` wrapper is required. `/bin/compatd` itself must not be removed if Linux apps are wanted.

## Live translation trace

Run `compat-trace` (or `compat-trace &`) in another shell. It reads `/dev/compat`, printing sequence, PID, Linux syscall name/number/arguments, target Kiwi syscall, and result. Trace records are also written to `/dev/kmsg`. `COMPAT_TRACE_GET_SEQ` / `COMPAT_TRACE_CLEAR` manage the ring. `kiwi_set_compat(KIWI_COMPAT_LINUX | KIWI_COMPAT_TRACE)` requests tracing; `KIWI_COMPAT_NONE` disables it.

## Current compatibility scope

- **Linux i386 ELF32** static executables are supported. Shell auto-detection also marks `PT_INTERP` userland, but dynamic ELF interpreters and shared-library loading are not complete.
- **x86-64 Linux binaries are not executed yet.** Kiwi's kernel and `compatd` run on 32-bit i686. Raw 64-bit instructions cannot execute on this kernel, and no full x86-64 emulator or dynamic x86-64 loader is claimed. The compatibility driver is the correct boundary for future x86-64 translation, but current tested binaries are Linux i386.
- Supported i386 Linux syscall translation includes: `exit`, `fork`, `read`, `write`, `open`, `creat`, `close`, `waitpid`, `execve`, `chdir`, `unlink`, `mkdir`, `rmdir`, `rename`, `dup`, `dup2`, `pipe`, `kill`, `lseek`, `brk`, `ioctl`, `getpid`, `getppid`, `gettid`, `getuid`, `getgid`, `geteuid`, `getegid`, `time`, `nanosleep`, `uname`, `getcwd`, `munmap`, `mprotect`, `access`, `ftruncate`, `fsync`, `fdatasync`, Linux `stat`/`fstat` conversion, `chmod/chown` no-op, `umask`, `times`, `futex` placeholder, and `exit_group`. Unsupported calls return `ENOSYS`.
- Linux `stat` is converted to i386 Linux layout. `stat64`, full `mmap` layout, readv/writev, openat, getdents, signals/TLS, dynamic linking, threading, permission enforcement, and 64-bit Linux syscalls are not fully implemented.
- Linux ELF execution requires `compatd` and a root (UID 0) process. After
  `logon` switches to another account, Linux apps are refused with
  `ENODEV`; native Kiwi programs keep working. The ramfs still has no Unix
  permission enforcement, and account verifiers reset at boot.

**Windows applications are not supported.** No Wine/PE/WOW64 translation is claimed.

Bundled Linux test binaries, when the `compatd` driver is running: `/home/linux-hello` (write+exit) and `/home/linux-fork` (fork+waitpid+write). Run either directly. Native Kiwi `/bin/hello` remains independent.
