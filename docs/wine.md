# Windows programs: the Wine port

Kiwi runs 32-bit Windows programs through `/bin/wine`, a small PE32 runner with
its own Win32 shims. It is built on Kiwi syscalls and the `gfx` toolkit, so it
needs no Linux compatibility layer, no `compatd` and no external DLLs.

This is **milestone 1**, not Wine. The bundled `wine/` tree (Wine 11.23) is the
reference for API names and behaviour; none of it is compiled or loaded. What
runs is a from-scratch loader plus a hand-written subset of kernel32/user32.

```
root@kiwi:~# wine --version
Kiwi Wine port 0.1 (Wine 11.23 tree, PE32/i386)
root@kiwi:~# wine --dlls
kernel32.dll: 29 functions
user32.dll:   2 functions
gdi32.dll:    not yet
root@kiwi:~# wine hello.exe
```

## Running programs

```
wine FILE.exe [args...]     run a PE32 program
wine --version
wine --dlls                 what the Win32 shim implements
```

A bare name is looked up as `<prefix>/drive_c/<name>`, then `<prefix>/<name>`,
then as a path relative to the current directory. The prefix is set in
`/etc/wine.conf`:

```
prefix=/home/wine
log=0
```

`log=1` prints loader tracing to stderr. `drive_c` is the C: drive:
`C:\WINDOWS\SYSTEM32` and backslash paths map to `/home/wine/drive_c/...`.
Imports are **not** read from DLL files on disk; they are resolved against the
built-in shim tables.

## The setup app

**Start > Wine setup** (or the desktop icon) opens a GUI for the port:

- edit the prefix and toggle loader logging, writing `/etc/wine.conf`;
- create the prefix tree (`drive_c/windows/system32`, `drive_c/users/root`);
- list every `.exe` under the prefix, with size and folder;
- **Run in window** starts a program as a desktop window (double-click or
  Enter on a row does the same);
- **Run in terminal** opens the Terminal app with `wine FILE.exe`, which is how
  console programs show their output;
- **Win32 API support** runs `wine --dlls` and shows the live export counts.

`desktop --app wine` opens the desktop straight into the setup window.

## What works

- **Images:** PE32/i386 (`MZ`, `PE\0\0`, machine `0x014c`, optional header
  `0x10b`), mapped at a private `mmap` and zero-filled to `SizeOfImage`.
  Sections are copied from the file; `SizeOfHeaders` is mapped too.
- **Relocations:** `IMAGE_REL_BASED_HIGHLOW` (type 3). The loader always maps
  the image wherever `mmap` puts it, so it applies the delta to every entry.
  An image that needs relocation but has no usable `.reloc` is rejected.
- **Imports:** by name, from the built-in kernel32/user32 tables. Ordinals,
  forwarders, delay imports and bound imports are not implemented.
- **Entry point:** called on a fresh 1 MB stack. Returning from the entry point
  behaves like `ExitProcess(0)`.
- **kernel32:** `ExitProcess GetStdHandle WriteFile ReadFile CreateFileA
  CloseHandle GetFileSize SetFilePointer GetCommandLineA GetModuleHandleA
  GetLastError SetLastError Sleep GetTickCount GetVersion OutputDebugStringA
  GetProcessHeap HeapAlloc HeapFree LocalAlloc LocalFree GetACP
  GetSystemDirectoryA GetTempPathA GetCurrentDirectoryA SetCurrentDirectoryA
  CreateDirectoryA DeleteFileA GetFileAttributesA`.
  Handles are Kiwi file descriptors; `C:\` paths become `/`.
- **user32:** `MessageBoxA` and `MessageBeep`. A message box is drawn with
  `gfx`: it becomes a real desktop window while the desktop runs, and falls
  back to a full-screen surface (or stderr without a framebuffer) otherwise.
  Enter, Esc, the OK button and the close button dismiss it.
- **Console:** `GetStdHandle`/`WriteFile` write to the inherited Kiwi tty, so a
  console EXE prints in the shell or in the desktop Terminal.
- **Paths:** drive letters are dropped and `\` becomes `/`; `C:\WINDOWS`
  resolves under the prefix only when the program asks for the system
  directory.

## What is not there yet

- PE32+ (x86-64), DLL images, exported functions from real DLLs, forwarding,
  ordinals, TLS, resources, exception handling, threads and fibers.
- Registry, COM/OLE, `gdi32`, `advapi32`, `shell32`, `msvcrt`/`ucrt`, and the
  CRT startup code those need. Test EXEs here have no CRT and call
  `mainCRTStartup` directly.
- Wine's own architecture: `ntdll`/`kernelbase` built from `wine/`, the Unix
  side, `wineserver`, the registry hive format, `winecfg`, and the WoW64
  layers. Those are the next milestones.
- No Windows security model: there are no tokens or ACLs, and every handle is
  just a Kiwi fd.

## Building a test EXE

The tests live in `tests/wine/` and are built by the Makefile with clang and
lld-link (no CRT, no Windows SDK):

```c
__declspec(dllimport) void __stdcall ExitProcess(unsigned int code);
__declspec(dllimport) int __stdcall MessageBoxA(void *, const char *, const char *, unsigned int);

void __stdcall mainCRTStartup(void)
{
    MessageBoxA(0, "Hello from a PE32 executable running on Kiwi!", "Kiwi Wine", 0x40);
    ExitProcess(0);
}
```

```sh
clang --target=i686-pc-windows-msvc -c hello.c -o hello.obj
llvm-dlltool -m i386 -k -d kernel32.def -l kernel32.lib
llvm-dlltool -m i386 -k -d user32.def -l user32.lib
lld-link /entry:mainCRTStartup /subsystem:windows /nodefaultlib \
    /base:0x10000000 /dynamicbase /out:hello.exe hello.obj kernel32.lib user32.lib
```

`make` produces `build/wine-pe/{hello,console}.exe` and installs them in
`/home/wine`.

## Adding an API

1. Implement a `__attribute__((stdcall))` function in
   [wine/kiwi/win32.c](../wine/kiwi/win32.c) (or [gui.c](../wine/kiwi/gui.c)).
2. Add `{ "ExactName", function }` to the kernel32 or user32 export table.
3. Declare it in the test's `.def` file and rebuild.

The loader itself is [wine/kiwi/pe.c](../wine/kiwi/pe.c); the entry/stack
switch is in [wine/kiwi/main.c](../wine/kiwi/main.c).

## Files

| path | what |
|------|------|
| `wine/kiwi/pe.c` | PE32 parser, mapper, relocations, imports |
| `wine/kiwi/win32.c` | kernel32 shims and the export tables |
| `wine/kiwi/gui.c` | `MessageBoxA` on `gfx` |
| `wine/kiwi/main.c` | `wine` command, prefix lookup, entry/stack |
| `tests/wine/` | CRT-free C test programs and `.def` files |
| `jslib/wine.js` | config/prefix helpers for the setup app |
| `jslib/apps/wine.js` | **Wine setup** desktop app |
| `rootfs/etc/wine.conf` | default prefix and logging |
