# The C compiler

Kiwi compiles C on Kiwi itself. `/bin/tcc` is [TinyCC](https://bellard.org/tcc/)
0.9.27 built against Kiwi's libc. `/bin/cc` is a gcc-compatible driver in
front of it, also installed as `gcc`, `c99` and `ar`. Together they
preprocess, compile, assemble and link in one process, and produce static
i386 ELF programs that run straight away.

```
root@kiwi:~# cd /home/src
root@kiwi:~/src# cc -Wall -O2 -o hello hello.c && ./hello
Hello from C on Kiwi 0.1.0 (i686)!
root@kiwi:~/src# ./script.c 5                 # #!/bin/tcc -run
fib(5) = 5
```

On the host, the same toolchain also exists as GNU cross compilers
(`tools/kiwi-cc`, `tools/kiwi-c++`) and as a host build of TinyCC
(`build/host/kiwi-tcc`). See [Cross compiling](#cross-compiling-on-the-host).
For C++, see [cpp.md](cpp.md).

## Commands

| command | what it is |
|---------|------------|
| `cc`, `gcc` | The C compiler driver: gcc command line, TinyCC underneath. |
| `c99` | `cc -std=c99`. |
| `tcc` | TinyCC itself, with its own options (`tcc -h`). |
| `ar` | Static libraries (`tcc -ar`): `ar rcs libfoo.a a.o b.o` (create/replace; `v` lists members as they are added). |

### Options

```
cc [options] file...    (.c sources, .o objects, .a archives, .S assembly)

  -o FILE          output name (default a.out)
  -c               compile to an object file only
  -E               preprocess only (to stdout, or -o)
  -I DIR  -D NAME[=VAL]  -U NAME  -include FILE  -isystem DIR  -nostdinc
  -L DIR  -l NAME  link against libNAME.a from the -L dirs and /usr/lib
  -Wall -Werror -w -Wno-...   warnings
  -g               debug information
  -MD -MF FILE     write a make dependency file
  -run FILE ARGS   compile FILE in memory and run it (see C scripts)
  -nostdlib        do not link crt1.o / libc.a / libtcc1.a
  -static          accepted (everything on Kiwi is static)
  --version  -dumpmachine (i386-kiwi)  -dumpversion  --help
```

**Accepted and ignored**, so existing build commands work unchanged:
`-O0..-O3 -Os`, `-march= -mtune= -m32 -msse*`, `-fPIC -fpie -fno-pic`,
`-fstack-protector*`, `-fomit-frame-pointer`, `-ffunction-sections`,
`-flto`, `-pipe`, `-pedantic`, `-ansi`, `-g3/-ggdb`, `-Wl,--gc-sections`.
`-lm -lc -lrt -ldl` are accepted too, since all of that lives in `libc.a`.

**Rejected with an explanation:**

- `-S`: TinyCC writes machine code directly and has no assembly output.
- `-shared`: Kiwi has no dynamic loader. Use `ar` instead.
- `-pthread`: Kiwi has no threads.
- C++ sources (`.cpp .cc .cxx`): see [cpp.md](cpp.md).

### Language

TinyCC implements C99 and most of C11, plus many GNU extensions:

- `__attribute__` (aligned, packed, section, noreturn, unused, ...);
- statement expressions `({ })`, `typeof`, `__builtin_expect`, computed
  `goto`;
- 64-bit `long long`;
- x87 80-bit `long double`;
- GNU inline assembly on i386, so `<sys/io.h>`'s `inb`/`outb` work.

Programs written for gcc usually compile unchanged. Code is not optimized.
TinyCC compiles very fast, but the output is slower than gcc `-O2`.

Predefined macros include `__TINYC__`, `__kiwi__`, `__unix__`, `__i386__`,
`__STDC_VERSION__ 199901L`, `__SIZE_TYPE__` and friends.

## Where things live (the sysroot)

| path | contents |
|------|----------|
| `/usr/include` | All of Kiwi's headers ([libc.md](libc.md)), plus `/usr/include/c++` for reference. |
| `/usr/lib/crt1.o` | Program entry (`_start`, which calls `__libc_main`). |
| `/usr/lib/crti.o`, `crtn.o` | Empty, kept for compatibility. |
| `/usr/lib/libc.a` | libc: stdio, stdlib, string, math, time, POSIX, Kiwi APIs, graphics (`gfx_*`, `ui_*`). |
| `/usr/lib/libm.a` | Empty. The math functions are in libc. |
| `/lib/tcc/libtcc1.a` | The compiler runtime: 64-bit division, float↔int64 conversion, `alloca`. |

Output files are static ELF32 executables with the text segment at
`0x40000000`, the Kiwi user base. There is no `PT_INTERP` and no dynamic
section. `/tmp` and the home directory are writable. Files you build live
in the compressed ramfs, so they are kept in RAM at about half size and
disappear at power-off.

## C scripts

`tcc -run` compiles to memory and jumps to `main`. With a `#!` line, a C
file is directly executable:

```c
#!/bin/tcc -run
#include <stdio.h>
int main(int argc, char **argv) { printf("hi %s\n", argc > 1 ? argv[1] : "there"); return 0; }
```

In `-run` mode the program does not link its own copy of libc. Its libc
calls resolve against the copy already inside `tcc`, so `malloc`, `stdout`
buffers and `exit()` are shared and behave normally. The table of those
symbols is generated at build time from `libc.a` by
[tools/tccsyms.sh](../tools/tccsyms.sh).

## Examples in /home/src

| file | shows |
|------|-------|
| `hello.c` | the basics: `cc -o hello hello.c` |
| `libctest.c` | 39 checks over strings, numbers, scanf, files, time, getopt, environment, setjmp, signals, UTF-8 and the Kiwi API |
| `script.c` | a `#!/bin/tcc -run` script |
| `window.c` | a classic-style GUI window using `<gfx/gfx.h>` and `<gfx/ui.h>` |
| `calc/` | a multi-file build with a static library (`cc -c`, `ar`, `-L. -lvec`) |

## Cross compiling on the host

After `make`, there are three ways to build Kiwi programs on the host:

```bash
tools/kiwi-cc  -O2 -Wall -o hello rootfs/home/src/hello.c   # GNU gcc for Kiwi
tools/kiwi-c++ -O2 -o demo programs/cxxdemo.cpp            # GNU g++ for Kiwi
build/host/kiwi-tcc -o hello rootfs/home/src/hello.c        # TinyCC, like inside Kiwi
```

`kiwi-cc` and `kiwi-c++` run the host gcc/g++ with:

- `-m32 -nostdinc -Iinclude -D__kiwi__`, no PIE and no stack protector;
- a link step equivalent to `crt0.o + your objects + [libkxx.a] + libc.a +
  libgcc.a`, using `lib/user.ld`.

Host libraries are never used, and `-lm` and friends are dropped. To ship
the result, put it under `rootfs/` and run `make`. Alternatively, drop the
source into `programs/` and the Makefile builds it as `/bin/<name>`.

## How it is built

- `third_party/tinycc/`: the TinyCC 0.9.27 sources needed for i386, with
  Kiwi's `config.h`. The patches are listed in
  [KIWI_PATCHES.md](../third_party/tinycc/KIWI_PATCHES.md).
- `/bin/tcc`: `tcc.c` compiled as a single unit (`ONE_SOURCE`) by gcc
  with Kiwi's headers, and linked with Kiwi's libc.
- `build/host/kiwi-tcc`: the same sources compiled for the host, with
  `build/root` as the sysroot. It builds `libtcc1.a`.
- `/usr/lib/libc.a`: the libc archive, debug info stripped. Because gcc
  calls `__udivmoddi4` for 64-bit division and TinyCC has no libgcc, libc
  carries its own copies ([lib/libgcc.c](../lib/libgcc.c)).

## Limitations

- No optimizer, no `-S`, no shared libraries, no threads.
- No `make`. Build with shell scripts or kbash command lines (`cc -c *.c`
  works, then link).
- Kiwi passes no environment across `exec`, so `CC`, `CFLAGS` and the like
  must be given on the command line.
