# Kiwi patches to TinyCC 0.9.27

Upstream: https://download.savannah.gnu.org/releases/tinycc/tcc-0.9.27.tar.bz2
(LGPL 2.1, see COPYING)

Only the i386 sources are kept: `tcc.c libtcc.c tccpp.c tccgen.c tccelf.c
tccasm.c tccrun.c tcctools.c i386-*.c/h`, the headers, `include/`, and
`lib/libtcc1.c lib/alloca86*.S`. `config.h` is Kiwi's own (upstream's
`configure` writes it). Every change is behind `CONFIG_TCC_KIWI`:

1. `i386-link.c`: `ELF_START_ADDR` is `0x40000000`, the start of Kiwi user
   space, instead of `0x08048000`.
2. `libtcc.c` `tcc_new()`: `static_link = 1` by default, since Kiwi has no
   dynamic loader.
3. `libtcc.c` `tcc_new()`: predefines `__kiwi__` instead of `__linux__`.
   gcc defines `__linux__` while building tcc, but Kiwi is not Linux.
4. `tcc.h`: no `CONFIG_TCC_BACKTRACE` or `CONFIG_TCC_BCHECK`. Both need
   `ucontext` and signal handlers, which Kiwi does not have.
5. `tccrun.c`: under `CONFIG_TCC_STATIC`, the `dlsym()` replacement used by
   `tcc -run` holds every global symbol of Kiwi's `libc.a`. The list is
   generated at build time by `tools/tccsyms.sh` into `kiwi_syms.h`.
6. `tccelf.c` `tcc_add_runtime()`: `-run` does not link `libc.a` into the
   program. Its libc calls resolve against tcc's own libc through (5), so
   the heap and stdio buffers are shared.

The same sources also build on the host as `build/host/kiwi-tcc`, a cross
compiler whose sysroot is `build/root` (via `-DCONFIG_SYSROOT`).
