# Headers and libc reference

Kiwi has its own C library ([lib/](../lib)) and headers
([include/](../include)). The same headers serve four compilers:

- gcc, for the kernel, libc and `programs/*.c`;
- g++, for C++ programs (see [cpp.md](cpp.md));
- TinyCC, as `cc`/`tcc` inside Kiwi (see [compiler.md](compiler.md));
- the host's `kiwi-cc`/`kiwi-c++` cross drivers.

Inside Kiwi they are installed in `/usr/include`, and `libc.a` is in
`/usr/lib`.

All headers include `<sys/cdefs.h>`, which provides:

- `__BEGIN_DECLS`/`__END_DECLS`, so declarations get `extern "C"` under C++;
- portable attribute macros (`__noreturn`, `__printflike`, ...) that
  expand correctly for gcc, g++ and TinyCC.

`<stdarg.h>`, `<stddef.h>` (`offsetof`) and `<math.h>` (`isnan`, `NAN`,
...) have TinyCC branches that do not need gcc builtins.

## ISO C

| header | provides |
|--------|----------|
| `assert.h` | `assert` (reports file, line and function, then aborts), `static_assert` |
| `ctype.h` | `isalpha` and the other classifiers, `isblank`, `isascii`, `tolower`/`toupper`. Real functions, plus fast macros in C. |
| `errno.h` | `errno` and ~80 codes (Linux numbering), `program_invocation_name` |
| `fenv.h` | rounding modes, `feclearexcept`/`fetestexcept`/`feraiseexcept`, `fegetenv`/`fesetenv` (x87) |
| `float.h` | `FLT_`/`DBL_`/`LDBL_` limits (x87 80-bit long double) |
| `inttypes.h` | `PRI*`/`SCN*` macros, `strtoimax`, `imaxabs`, `imaxdiv` |
| `iso646.h` `stdalign.h` `stdbool.h` `stdnoreturn.h` | the C99/C11 spellings |
| `limits.h` | integer limits, plus Kiwi's `PATH_MAX` (256), `NAME_MAX` (63), `OPEN_MAX` (64), `PIPE_BUF`, `PAGESIZE` |
| `locale.h` | `setlocale` (the "C" locale, also accepted as "POSIX" or "C.UTF-8"), `localeconv` |
| `math.h` | Everything in C99, in double, `f` and `l` forms: trig, hyperbolic, `exp`/`log`, `pow`, `cbrt`, `hypot`, `erf`/`erfc`, `tgamma`/`lgamma`, rounding, `fmod`/`remainder`/`remquo`, `fma`, `nextafter`, `frexp`/`ldexp`/`scalbn`/`ilogb`/`logb`, classification macros. Computed on the x87. |
| `setjmp.h` | `setjmp`/`longjmp`, `sigsetjmp`/`siglongjmp`, `_setjmp` |
| `signal.h` | signal numbers, `signal`, `sigaction`, `raise`, `kill`, `killpg`, sigset functions (see notes) |
| `stdarg.h` `stddef.h` `stdint.h` | `va_list`; `size_t`/`ssize_t`/`ptrdiff_t`/`wchar_t`/`max_align_t`/`NULL`/`offsetof`; exact-width types and limits |
| `stdio.h` | Buffered `FILE` streams (`fopen fdopen freopen fclose fflush setvbuf`), full `printf` family (`%d %i %u %o %x %c %s %p %f %e %g %n`, flags, `*` widths, `hh h l ll j z t L`), `scanf` family (`%[set]`, `%n`, `*`), `getline`/`getdelim`, `ungetc`, `fseek`/`ftell`/`fgetpos`, `tmpfile`/`tmpnam`, `popen`/`pclose` (through kbash), `asprintf`, `dprintf`, `perror`, `remove`/`rename` |
| `stdlib.h` | `malloc`/`calloc`/`realloc`/`free`, `aligned_alloc`/`posix_memalign`/`memalign`; `exit`/`atexit`/`quick_exit`/`_Exit`/`abort`; `getenv`/`setenv`/`unsetenv`/`putenv`/`clearenv`, `system`; string-to-number conversions; `div`; `rand`/`random`/`drand48`; `qsort`/`bsearch`; `realpath`; `mkstemp`/`mkdtemp`/`mktemp`; UTF-8 `mbtowc` and friends |
| `string.h` | The `mem*`/`str*` set plus `strtok_r`, `strsep`, `stpcpy`, `strlcpy`/`strlcat`, `strndup`, `memmem`, `memrchr`, `strcasestr`, `strchrnul`, `strerror_r`, `strsignal` |
| `time.h` | `time`, `clock`, `clock_gettime`/`getres`, `nanosleep`, `gmtime`/`localtime` (`_r` too), `mktime`/`timegm` (they normalize fields), `strftime` (all common conversions, ISO weeks), `strptime`, `asctime`/`ctime`, `difftime`, `timespec_get` |
| `wchar.h` `wctype.h` | wide strings (`wcslen` ... `wcstol`); UTF-8 conversion (`mbrtowc`, `wcrtomb`, `mbsrtowcs`, ...); `wcwidth`; `fgetwc`/`fputwc`; wide classification |

## POSIX and BSD

| header | provides |
|--------|----------|
| `unistd.h` | `read write pread pwrite close lseek dup dup2 pipe`; `fork vfork execve execv execvp execl execlp execle _exit`; `getpid getppid getpgid setpgid setsid`; `chdir getcwd unlink rmdir access truncate ftruncate fsync`; `sleep usleep`; `getuid` and friends (always 0); `sysconf pathconf gethostname getpagesize sbrk brk isatty ttyname`; `getopt` |
| `fcntl.h` | `open` (`O_RDONLY O_WRONLY O_RDWR O_CREAT O_EXCL O_TRUNC O_APPEND O_DIRECTORY`; other flags accepted), `creat`, `fcntl` (`F_DUPFD`, flag queries) |
| `dirent.h` | `opendir fdopendir readdir closedir rewinddir telldir seekdir dirfd scandir alphasort`. `struct dirent` also has `d_size` and `d_csize` (compressed size). |
| `getopt.h` | `getopt_long`, `getopt_long_only` |
| `sys/types.h` | `pid_t off_t mode_t time_t` (64-bit) and the BSD `u_int*` names |
| `sys/stat.h` | `stat fstat lstat mkdir chmod umask`; `S_IS*` and mode bits. `st_csize` is the compressed size in RAM. |
| `sys/wait.h` | `wait`, `waitpid`, `WIFEXITED` and friends |
| `sys/time.h` | `gettimeofday`, `timeradd` and friends |
| `sys/mman.h` | `mmap` (anonymous, `/dev/fb0`, `/dev/shm`), `munmap`, `shm_open` (size with `ftruncate`; `shm_unlink` is accepted, segments go away with their last descriptor), `mprotect`/`msync`/`madvise` (they succeed without doing anything) |
| `sys/ioctl.h` | `ioctl` |
| `sys/utsname.h` | `uname` |
| `sys/uio.h` | `readv`, `writev` |
| `sys/resource.h` | `getrlimit`, `setrlimit`, `getrusage` |
| `sys/param.h` | `MIN`, `MAX`, `MAXPATHLEN`, `howmany`, `roundup`, `nitems` |
| `termios.h` | `tcgetattr`/`tcsetattr`/`cfmakeraw` on Kiwi's cooked/raw tty |
| `pwd.h` `grp.h` | the user database: just `root` (uid 0, home `/root`, shell `/bin/kbash`) |
| `libgen.h` | `basename`, `dirname` |
| `fnmatch.h` | shell wildcards (`* ? [a-z] [!x]`, `FNM_PATHNAME`/`PERIOD`/`CASEFOLD`) |
| `err.h` | `err`, `errx`, `warn`, `warnx` and the `v` forms |
| `sched.h` `utime.h` `paths.h` `sysexits.h` `endian.h` `byteswap.h` `alloca.h` `malloc.h` `memory.h` `strings.h` | the usual small ones |

## Kiwi

| header | provides |
|--------|----------|
| `kiwi/kiwi.h` | Memory compression (`kz_stat`, `kz_ctl`), processes (`kiwi_ps`, `kiwi_spawn`), tty control, uptime, `kinfo()` kernel introspection, `kiwi_peek()` physical memory, `kiwi_poweroff()` |
| `kiwi/abi.h` | The kernel ABI: system call numbers, errno values, open flags, and the `kiwi_*` structs |
| `kiwi/kinfo.h` | Introspection records: system, GDT, IDT, IRQ counts, memory map, page tables, PCI, zram, font |
| `kiwi/panic.h` | STOP codes and `kiwi_panic()` (see [panic.md](panic.md)) |
| `kiwi/shm.h` | Named shared memory on `/dev/shm`. `shm_open()` in `sys/mman.h` is built on it. |
| `kiwi/wm.h` | The desktop window protocol (see [desktop.md](desktop.md)) |
| `kiwi/fb.h` `kiwi/input.h` | Framebuffer ioctls; keyboard and mouse events |
| `kiwi/cpu.h` `cpuid.h` `sys/io.h` | `rdtsc`, CPU vendor and brand, `cpuid`; `iopl()` plus inline `inb`/`outb`, and `port_in`/`port_out` |
| `gfx/gfx.h` `gfx/ui.h` `gfx/colors.h` | The classic GUI library: a double-buffered framebuffer, primitives, VGA-font text, cursor, input; bevels, windows, buttons, check boxes, fields, scroll bars, progress bars. Also `gfx_open_window` for a desktop window, and backgrounds (`gfx_wallpaper`, `gfx_load_bmp`). |

## Behaviour to know about

- **Single user.** Every process is root. The ramfs keeps no owners or
  permission bits: `chmod` and `chown` succeed, and `stat` reports `0755`
  for directories and `0644` for files.
- **Signals.** The kernel's only signal action is termination (`kill`, or
  `^C` on the foreground process group). Handlers set with
  `signal`/`sigaction` run when the program calls `raise()` itself, which
  includes `abort()` calling `SIGABRT`. They do not run for signals sent by
  other processes.
- **Environment.** `environ`, `setenv` and `getenv` work within a process,
  but the kernel passes an empty environment across `exec` and `spawn`.
- **Time.** There are no time zones: local time is UTC. `clock()` is
  milliseconds since boot, so `CLOCKS_PER_SEC` is 1000.
- **Files.** `tmpfile()` files are removed by `exit()`. `link`, `symlink`
  and `mkfifo` return `ENOSYS`.
- **Exit.** `exit()` runs `atexit` handlers, C++ static destructors and
  `.fini_array`, and flushes every open stream. `__libc_main` runs
  `.preinit_array`/`.init_array` before `main`.
- **Compiler helpers.** libc defines `__udivmoddi4` and `__divmoddi4`
  (normally from libgcc), so TinyCC-linked programs can use the
  gcc-compiled `libc.a`.
