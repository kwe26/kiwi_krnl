# Kiwi

An experimental Unix-like kernel written from scratch for 32-bit x86. It has
heavy memory compression, its own libc and Unix headers, a userland written
mostly in JavaScript (on QuickJS), and a modern Windows 11-style translucent desktop GUI. The kernel's
low-level internals are open to JavaScript. It can compile C on Kiwi itself
(TinyCC behind a gcc-style `cc`), and C++ is cross-built with g++. Fatal
kernel errors stop on a blue screen. It boots in QEMU.

Documentation is in [docs/](docs/README.md):
[panic](docs/panic.md), [C compiler](docs/compiler.md), [C++](docs/cpp.md),
the [desktop](docs/desktop.md), [drivers](docs/drivers.md), the
[Wine port](docs/wine.md) and the [headers and libc](docs/libc.md).

```
Kiwi 0.1.0 (i686) - init is JavaScript (QuickJS), pid 1
root@kiwi:~# kjs demo.js
after 150000 objects   resident   19 MB   compressed     0 B
after sleeping         resident  212 KB   compressed   18 MB
after reading it all   resident   18 MB   compressed  764 KB
```

## Quick start

```bash
sudo apt-get install gcc gcc-multilib g++ g++-multilib make bzip2 qemu-system-x86
make            # kernel, libc, QuickJS, programs, initrd
make run-nox    # boot with the serial console in this terminal (Ctrl-A X quits QEMU)
make run        # VGA window, plus serial on this terminal (type `desktop` for the GUI)
make check      # syntax-check every JS file with a host build of kjs
make iso        # build/kiwi.iso; GRUB multiboot ISO when grub-mkrescue exists
```

The GUI has a Windows 11-style `logon` surface that verifies kernel account passwords (`/etc/desk.conf` chooses the shell or logon session), translucent DWM-style blur, `/dev/gpu0`, `/dev/net0`, `/dev/compat`, `network`, `compatd`, `compat-trace`, and `netd` drivers. `make run` selects QEMU e1000 networking. See [docs/compatibility.md](docs/compatibility.md), [docs/drivers.md](docs/drivers.md), [docs/desktop.md](docs/desktop.md), and [docs/users.md](docs/users.md).

You can pass kernel options with `APPEND`, for example
`make run-nox APPEND="zbudget=8 zproactive=3"`.

| option         | meaning                                                       |
|----------------|---------------------------------------------------------------|
| `zbudget=MB`   | maximum resident user memory before pages are compressed      |
| `zproactive=N` | idle thread compresses pages untouched for N scans (0 = off)  |
| `init=/path`   | first program to run (default `/bin/init`)                    |
| `panic=key\|halt\|N` | after a kernel panic: wait for a key (default), stay, or reboot after N s |
| `bsod=off`     | plain-text panic report instead of the blue screen            |

`tools/kiwitest.py` boots the system and types commands over the serial
port. It is used for testing:

```bash
tools/kiwitest.py 'ls -l /bin' 'memhog 16' 'memstat'
tools/kiwitest.py --append zbudget=4 --screenshot vga.png 'kfetch'
tools/kiwitest.py --window              # QEMU window that stays open
tools/kiwitest.py --window 'kedit demo.js'   # run commands, then keep the window
```

With `--window`, QEMU keeps running after the scripted commands. The
serial console streams to your terminal, and what you type there goes to
Kiwi too (or type in the window itself). It stops when you close the
window, run `halt`, or press Ctrl-] in the terminal. `--display sdl` picks
a different QEMU backend.

## Memory compression

There are three layers, all in the kernel:

1. **zram: compressed user pages** ([kernel/zram.c](kernel/zram.c))
   - Every user frame is tracked in a reverse map. Resident user memory is
     capped by a budget. When a process needs a frame beyond the budget, a
     clock sweep evicts a page whose accessed bit is clear by compressing it
     into a pool. The PTE then holds a slot number (`PTE_Z`), and the next
     touch page-faults it back in.
   - Pool objects are:
     - **same-filled** pages (zero pages and the like), which store no data;
     - **LZ** pages, compressed by fast KLZ on the allocation path;
     - **LZ+Huffman** pages, compressed by the idle thread, which has CPU
       to spare;
     - **raw** pages that don't compress.
   - Objects are **deduplicated** by content hash with reference counts, so
     identical pages are stored once. That covers several processes
     running the same binary, and `fork()` children, which share compressed
     pages without copying.
   - **Proactive compression**: when nothing is runnable, the idle thread
     ages pages and compresses any that nobody touched for a few scans.
     Sleeping processes shrink on their own. `kjs demo.js` shows a JS heap
     going from 19 MB resident to 200 KB.
2. **Compressed ramfs** ([kernel/ramfs.c](kernel/ramfs.c))
   - A file at rest is only its packed blob, whichever is smallest of
     KLZ+Huffman, KLZ, or raw.
   - Opening a file inflates it into a cache shared by all descriptors. The
     last close re-compresses it if it was modified.
   - `ls -l` shows both the logical size and the bytes actually held in RAM.
3. **Compressed initrd** ([tools/mkinitrd.c](tools/mkinitrd.c))
   - Files are packed once on the host with the same code
     ([common/lz.c](common/lz.c), [common/huff.c](common/huff.c)).
   - The kernel adopts the blobs as they are, so nothing is re-compressed
     at boot.

`memstat` shows all of it, and can tune it at runtime (`-b MB`, `-p N`,
`-c`, `-w`).

## Layout

```
kernel/       the kernel: boot, GDT/IDT, paging, zram, ramfs, processes, syscalls, console,
              /dev, framebuffer, PS/2 mouse, PCI, mmap, kinfo
common/       code shared by kernel, libc and host tools: KLZ, Huffman, heap allocator
include/      the custom headers (listed below); include/c++: the C++ library subset
lib/          libc: crt0, syscalls, stdio (printf/scanf), stdlib, string, math (x87), time,
              POSIX extras, wide chars, the graphics library (gfx.c, gfxui.c, gfxwall.c);
              lib/cxx: the C++ runtime (libkxx.a)
programs/     every program; the Makefile builds whatever is here:
  *.c           one C file = one program        (hello, memhog, gfxdemo, cc, zramd)
  *.cpp         one C++ file = one program      (cxxdemo, built with g++)
  <dir>/*.c     multi-file C program            (kjs = QuickJS host)
  *.js          JavaScript program, #!/bin/kjs  (init, kbash, kedit, ls, cat, grep, ...)
jslib/        JavaScript system libraries, installed in /lib/js (apps/: GUI apps)
rootfs/       files copied into the root filesystem (/etc, /home, /tmp)
tools/        mkinitrd, kiwitest.py (QEMU driver), ksyms.sh, tccsyms.sh, kiwi-cc/kiwi-c++
docs/         documentation
third_party/quickjs/   QuickJS 2026-06-04 (one small patch, see KIWI_PATCHES.md)
third_party/tinycc/    TinyCC 0.9.27, the C compiler (patches in KIWI_PATCHES.md)
```

## Kernel

- Multiboot boot (QEMU `-kernel`).
- Identity-mapped 4 MB kernel pages. User space is 1 GB to 3 GB, with
  demand-zero heap and stack.
- Preemptive round-robin scheduling. The kernel itself is non-preemptible.
- FPU/SSE state saved per process, because JavaScript numbers are doubles.
- System calls through `int $0x80`, listed in
  [include/kiwi/abi.h](include/kiwi/abi.h):
  - files: `open read write lseek close stat fstat readdir mkdir unlink rename ftruncate`
  - processes: `fork execve spawn waitpid exit kill setpgid getpid getppid`
  - fds: `pipe dup dup2`
  - memory: `sbrk mmap munmap`
  - other: `sleep time uname ioctl ps poweroff panic`
  - compression: `kzstat kzctl`
  - low level: `kinfo peek portio iopl`
- `execve` runs ELF binaries and `#!` scripts. JS programs are just files
  starting with `#!/bin/kjs`.
- `spawn` creates a process without copying the caller's address space
  (posix_spawn style). The JS shell uses it, since forking a JS heap would
  be wasteful.
- Console: VGA text mode with an ANSI escape interpreter, mirrored to COM1.
  Input comes from the PS/2 keyboard and the serial port, through a tty
  line discipline.
  - cooked mode handles echo, backspace and `^C`, which kills the
    foreground process group;
  - raw mode passes keys through unchanged.
- Devices in `/dev`:

  | device       | what it is                                                     |
  |--------------|----------------------------------------------------------------|
  | `null`       | discards writes, reads nothing                                 |
  | `zero`       | reads zeros                                                    |
  | `kmsg`       | the kernel log                                                 |
  | `tty`        | the console                                                    |
  | `fb0`        | Bochs/QEMU linear framebuffer: ioctl to set the mode, then mmap |
  | `input`      | keyboard and mouse events; opening it grabs the keyboard        |
  | `shm`        | named shared memory segments: ioctl to bind a name, then mmap   |

- Graphics: the text mode's VGA registers, palette and BIOS font are saved
  at boot. Leaving graphics mode puts them back, so the console returns
  intact.
- Kernel panics stop the machine on a blue screen showing:
  - the STOP code and its parameters;
  - the registers and control registers;
  - the current process and memory state;
  - a symbolized stack trace (the kernel is linked twice to embed its symbol
    table);
  - the end of the kernel log.

  This works even from the graphical desktop. To try it: `kpanic`,
  `kpanic -t pf` for a real kernel page fault, or Ctrl+Scroll Lock twice.
  See [docs/panic.md](docs/panic.md).

## Headers

All headers are in `include/`. Programs compile with `-nostdinc` against
this directory only. Inside Kiwi it is installed as `/usr/include`. Every
header works from C, from C++ (`extern "C"` through `<sys/cdefs.h>`), and
from TinyCC. The full list is in [docs/libc.md](docs/libc.md).

- **ISO C:** `assert ctype errno fenv float inttypes iso646 limits locale
  math setjmp signal stdalign stdarg stdbool stddef stdint stdio stdlib
  stdnoreturn string time wchar wctype`
- **POSIX/BSD:** `unistd fcntl dirent getopt termios pwd grp libgen fnmatch
  err sched utime paths sysexits endian byteswap strings alloca malloc
  memory` and `sys/` `types stat wait time mman ioctl utsname uio resource
  param io cdefs`
- **Low level:** `cpuid.h`; `kiwi/cpu.h` (rdtsc, cpu_vendor, cpu_brand);
  `kiwi/kiwi.h` (compression, ps, spawn, `kinfo`, `kiwi_peek`);
  `kiwi/panic.h` (STOP codes, `kiwi_panic`); `kiwi/shm.h` (shared memory);
  `kiwi/wm.h` (the desktop window protocol)
- **Kernel ABI:** `kiwi/abi.h` (syscalls, errno, structs);
  `kiwi/kinfo.h` (introspection: GDT, IDT, IRQs, page tables, PCI, zram,
  font); `kiwi/fb.h` (framebuffer); `kiwi/input.h` (key and mouse events)
- **GUI:**
  - `gfx/gfx.h`: double-buffered drawing, clipping, lines, gradients,
    ASCII-art bitmaps, VGA-font text, software cursor, input events,
    desktop windows (`gfx_open_window`), backgrounds (`gfx_wallpaper`);
  - `gfx/ui.h`: modern rounded controls, translucent surfaces, accent
    states, windows, buttons, check boxes, fields, scroll bars, progress bars
    and group boxes; `gfx_blend`, `gfx_round_blend`, `gfx_round_frame` provide
    real source-over alpha blending;
  - `gfx/colors.h`: the 16-color palette and the UI scheme.
- **C++ (`include/c++`):** `<iostream> <sstream> <fstream> <iomanip>
  <string> <string_view> <vector> <array> <map> <set> <unordered_map>
  <memory> <functional> <algorithm> <numeric> <utility> <type_traits>
  <limits> <iterator> <new> <initializer_list>` and the `<cstdio>`-style
  wrappers. See [docs/cpp.md](docs/cpp.md).

`gfxdemo` is a C program that uses the GUI headers directly. Inside the
desktop it runs as a window.

## Compilers

Inside Kiwi, `cc`, `gcc` and `c99` are a gcc-compatible driver for TinyCC
(`/bin/tcc`), and `ar` builds static libraries:

```
root@kiwi:~# cd /home/src
root@kiwi:~/src# cc -Wall -O2 -o libctest libctest.c -lm && ./libctest
...
39/39 checks passed - all good
root@kiwi:~/src# ./script.c 10        # a C script: #!/bin/tcc -run
```

C++ is cross-compiled on the host with g++ against Kiwi's C++ headers and
runtime: `programs/*.cpp`, or `tools/kiwi-c++ -o prog prog.cpp`. On the host,
`tools/kiwi-cc` does the same for C with gcc. See
[docs/compiler.md](docs/compiler.md) and [docs/cpp.md](docs/cpp.md).

## Drivers

User-space drivers are programs described in `/etc/drivers/*.conf`.
`init` starts the ones marked `autostart=yes`. Manage them with `drv`
(`list`, `start`, `stop`, `restart`, `status`) or the desktop's Drivers
app. `crashdrv NAME` makes a driver fail on purpose so failure handling can
be tested. The example driver, `zramd`, compresses idle memory when RAM
runs low. See [docs/drivers.md](docs/drivers.md).

## Modern desktop (Windows 11-style)

Run `desktop` (or its alias `startx`). It is JavaScript: [jslib/gui.js](jslib/gui.js)
is the window manager and widget toolkit, and the apps live in
[jslib/apps/](jslib/apps).

- **Desktop:** a `windows11` pattern, other patterns, colours, gradients or
  BMP images (see [docs/desktop.md](docs/desktop.md)); rounded translucent
  windows and taskbar; centered Start/task buttons; clock, date and user
  profile; real alpha blending; and configurable `transparency`.
- **User system:** `sys.user()` exposes the real kernel identity. The
  **Users and session** app changes display names, sets kernel-checked
  passwords, creates accounts, and chooses the boot session in
  `/etc/desk.conf`. Root is passwordless; other accounts are verified with
  `$5$` SHA-256 crypt. Accounts live in kernel memory and reset at boot.
- **Context menus:** right-click the desktop, a title bar, a taskbar button
  or inside a window.
- **C programs as windows:** graphics programs using `<gfx/gfx.h>` (such as
  `gfxdemo`, or `gfxdemo &` typed in the Command Prompt) open as desktop
  windows instead of taking over the screen.
- **Windows:** you can drag, raise, minimize to the taskbar, maximize
  (double-click the title), resize with an outline, and close them. Keyboard shortcuts: Alt+Tab, Alt+F4, Ctrl+Esc.
- **Widgets:** labels, buttons, check boxes, text fields, list views with
  columns, icons and scroll bars, text areas, tabs, progress bars, graphs
  and canvases.
- **Kernel Inspector** has these tabs:
  - System: kernel image, heap, RAM, uptime, RTC (read through CMOS
    ports), PIT counter;
  - CPU: CPUID, TSC clock, CR0/CR2/CR3/CR4 and EFLAGS decoded;
  - Tables: the live GDT and IDT;
  - IRQs: live interrupt counters;
  - PCI: enumerated from JavaScript through ports 0xCF8/0xCFC;
  - Memory: the E820 map and a zram object-size histogram;
  - Pages: each process's page tables, showing which ranges are resident,
    compressed or device memory;
  - Log: the kernel log.
- **Task Manager:** a process list with resident and compressed memory, a
  live graph of resident memory against zram, End Process and Compress Now.
- **Other apps:** File Manager (browses the ramfs showing compressed
  sizes), Notepad, Calculator, Terminal (a persistent synchronous `kbash` session; a trailing `&` uses kbash jobs), Drivers, Wine setup, Backgrounds and About.
- **Shut Down:** exits to the shell or powers off.

The mouse is a QEMU PS/2 mouse. Click into the QEMU window to grab it, and
press Ctrl+Alt+G to release it. While the GUI runs, typing on the serial
console also arrives as key events.

## Windows programs (Wine port)

`/bin/wine` runs 32-bit Windows PE executables with its own PE32 loader and a
hand-written kernel32/user32 subset on top of Kiwi syscalls and `gfx`. It needs
no Linux compatibility layer and no external DLLs.

```
root@kiwi:~# wine hello.exe        # a real MessageBox window on the desktop
root@kiwi:~# wine --dlls
kernel32.dll: 29 functions
user32.dll:   2 functions
gdi32.dll:    not yet
```

The loader maps PE32/i386 images, applies base relocations and resolves imports
against its built-in shims. `MessageBoxA` becomes a desktop window when the
desktop runs; console programs use the inherited terminal. The **Wine setup**
app edits `/etc/wine.conf`, creates the prefix tree, lists `.exe` files and runs
them in a window or in the Terminal.

This is milestone 1, not a full Wine port: there are no DLL images, PE32+,
TLS, threads, registry, `gdi32` or Wine's Unix side yet. The bundled `wine/`
tree (11.23) is the reference for future API work. See
[docs/wine.md](docs/wine.md) for the exact supported surface.

## Low-level access from JavaScript

The `kernel` module exposes the machine. `hw` ([jslib/hw.js](jslib/hw.js))
builds on it in plain JavaScript.

```js
import * as kernel from 'kernel';
import hw from 'hw';
kernel.outb(0x70, 0x0A); kernel.inb(0x71);      // raw port I/O (the process gets IOPL 3)
kernel.cpuid(1); kernel.rdtsc(); kernel.eflags();
kernel.system();                                // CR0-CR4, GDTR/IDTR, TSS, kernel layout
kernel.gdt(); kernel.idt();                     // raw descriptor tables -> hw.decodeGdt/decodeIdt
kernel.irqs(); kernel.memoryMap(); kernel.pci(); kernel.zram();
kernel.pagemap(pid);                            // PTEs of any process -> hw.pagemap / hw.pageRanges
kernel.proc(pid);                               // kernel stack, page directory, VMAs, fds
kernel.peek(0xB8000, 160);                      // physical memory
kernel.panic(kernel.KP_MANUALLY_INITIATED_CRASH, 'why');  // blue screen
hw.pciScan(); hw.rtc(); hw.pitCounter(); hw.cpuInfo(); hw.tscMHz(sys);
```

Command-line tools built on these:

| tool               | what it shows                                                  |
|--------------------|----------------------------------------------------------------|
| `lspci`            | PCI devices, scanned in JavaScript                             |
| `cpuinfo [-t]`     | CPU details, control registers, and (with `-t`) the GDT and IDT |
| `lsirq`            | interrupt counters                                             |
| `pagemap [pid]`    | a process's page-table ranges                                  |
| `procinfo [pid]`   | the kernel's view of a process                                 |
| `peek ADDR [LEN]`  | a hexdump of physical memory                                   |
| `dmesg`            | the kernel log                                                 |
| `kpanic [-t pf]`   | crash the kernel on purpose: the blue screen                   |

## The JavaScript userland

`kjs` ([programs/kjs/main.c](programs/kjs/main.c)) embeds QuickJS:

- It runs ES modules and has an event loop for `setTimeout` and promises.
- It exposes the kernel as the native module `sys`.
- Bare imports resolve to the system library: `import fs from 'fs'` loads
  `/lib/js/fs.js`.

```js
import * as sys from 'sys';
import fs from 'fs';
import kz from 'kz';
console.log(fs.readdir('/bin').length, 'programs;', kz.stats().zRatio.toFixed(1) + 'x zram ratio');
const pid = sys.spawn('/bin/ls', ['ls', '-l'], { stdout: 1 });
sys.wait(pid);
```

System libraries ([jslib/](jslib)):

| library    | contents                                                |
|------------|---------------------------------------------------------|
| `fs`       | file system helpers                                     |
| `path`     | path manipulation                                       |
| `tty`      | ANSI output and key decoding                            |
| `fmt`      | tables, sizes, bars, sprintf                            |
| `proc`     | which, spawn, run, capture                              |
| `args`     | getopt-style option parsing                             |
| `readline` | line editor with history and completion                 |
| `kz`       | memory compression statistics and controls              |
| `repl`     | the interactive JavaScript prompt                       |
| `hw`       | PCI, CMOS, PIT, CPUID, and descriptor/page-table decoders, all in JS |
| `gui`      | modern translucent window manager, widgets and icons |

Programs:

- `init` is PID 1, written in JS.
- **kbash** is the shell:
  - pipes, `> >> < 2> 2>&1`, `&& || ; &`;
  - `$VAR`, `$(cmd)`, and `$((expr))` evaluated as JavaScript;
  - globbing, quoting, aliases, jobs, history, tab completion;
  - scripts, and `= expr` to evaluate JavaScript inline.
- **kedit** is a full-screen editor with syntax highlighting, search,
  go-to-line, cut and paste, and undo.
- Utilities: `ls cat echo grep wc head tail cp mv rm mkdir touch tree
  hexdump ps kill free memstat uptime uname date sleep clear halt kfetch`.
- `kjs` starts a JavaScript REPL.

The C programs `hello` and `memhog` show the libc side. `memhog 32`
allocates and verifies 32 MB while the kernel compresses it underneath.

## Adding a program

Drop `programs/foo.js` (or `programs/foo.c`, or `programs/foo.cpp`) in and
run `make`. It becomes `/bin/foo`. JS files are syntax-checked at build
time. C programs compile with `-nostdinc` against `include/` and link with
`lib/`. C++ programs also get `include/c++` and `libkxx.a`. You can also
write and compile C inside Kiwi with `kedit` and `cc`.
