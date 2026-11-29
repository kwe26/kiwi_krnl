# Kiwi documentation

| document | about |
|----------|-------|
| [panic.md](panic.md) | The blue screen: what a kernel panic shows, STOP codes, symbolized stack traces, crashing on purpose (`kpanic`, Ctrl+Scroll Lock, `kernel.panic()`), and `panic=`/`bsod=` boot options |
| [compiler.md](compiler.md) | The C compiler inside Kiwi (`cc`, `gcc`, `c99`, `tcc`, `ar`): options, the sysroot, C scripts with `#!/bin/tcc -run`, examples, and cross compiling with `kiwi-cc` |
| [cpp.md](cpp.md) | C++ with g++: building, the `include/c++` library subset, the `libkxx` runtime, and what is left out |
| [desktop.md](desktop.md) | The desktop as a window server for C graphics programs, right-click context menus, and backgrounds (patterns, colours, gradients, BMP images) |
| [compatibility.md](compatibility.md) | Limited i386 Linux ELF compatibility and live `compat-trace` Linux→Kiwi syscall tracing |
| [drivers.md](drivers.md) | User-space drivers: `drv`, `crashdrv`, the Drivers app, and how to write one (example: `zramd`) |
| [libc.md](libc.md) | Every header and what libc implements, plus the places where Kiwi differs from a full Unix |

The top-level [README](../README.md) covers building, booting, memory
compression, the kernel, the JavaScript userland and the desktop.
