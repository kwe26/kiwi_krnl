# The desktop: modern interface, translucent effects, user system

## LogonUI

`logon` starts a Windows 11-style logon surface. `desktop --logon`, or
`logon --desktop`, lists the kernel accounts and signs in to the desktop.
Root is passwordless; every other account needs its password, which the
kernel verifies against a `$5$` SHA-256 crypt verifier. Tab (or clicking the
name) switches accounts. `/etc/desk.conf` selects the boot session:
`session=user` (the default) starts `logon --desktop`; `session=shell` starts `/bin/kbash`.
See [users.md](users.md).


`desktop` (or `startx`) starts the Windows 11-style Kiwi desktop. It uses
rounded controls, a centered taskbar, modern window buttons, hover states,
and **real software source-over translucency**, not just translucent-looking
colors. The desktop recomposes its backdrop and uses `gfx_round_blend()` /
`gfx_blend()`; applications can use the same APIs. `blur=1` enables DWM-style backdrop blur via `gfx_round_blur()`. `gfx.gpuInfo()` reports the `/dev/gpu0` backend; `hardwareAccel=false` means the honest `kiwi-software-dwm` backend. **Stopping `gpu` disables every modern operation and restores classic rendering; no modern source-over/blur fallback is drawn.** `gfx.gpuDriverActive()` reports this live state.

It is written in JavaScript ([jslib/gui.js](../jslib/gui.js)). Besides its
own apps, it acts as a window server for C programs. The default background
is `pattern:windows11`; `transparency=1` in `/etc/desktop.conf` controls
translucent windows, taskbar, Start menu, and context menus. The **User
system** app shows kernel identity, edits a persistent display-name profile,
and toggles translucency. See [users.md](users.md) for accounts and passwords.

## User system

`/etc/kiwi-user.conf` stores `displayName` for the desktop. Kernel account
name, UID/GID, home, shell, and administrator status come from `sys.user()`
(and the POSIX user APIs). The **Users and session** app sets passwords,
adds accounts, and writes `/etc/desk.conf`. See [users.md](users.md).


## Wine setup

**Wine setup** (Start menu or desktop icon) configures the Windows prefix for
`/bin/wine`: it edits `/etc/wine.conf`, creates `drive_c` and its
`windows/system32` tree, lists every `.exe` under the prefix and runs a
selected program in a desktop window or in the Terminal. The *Win32 API
support* pane runs `wine --dlls` and shows what the current shim implements.
`desktop --app wine` opens the desktop straight into this window. See
[wine.md](wine.md).

## Graphics programs as windows

Normally a program that uses `<gfx/gfx.h>` takes over the whole screen.
While the desktop is running, it gets a window there instead:

```c
if (gfx_open_window("My program", 400, 300) < 0)   /* a 400x300 window on the desktop */
    gfx_open(800, 600);                             /* no desktop: full screen as before */
...
gfx_event ev;
int r = gfx_poll(&ev, 50);
if (r < 0 || (r > 0 && ev.type == EV_CLOSE))        /* close button, or the desktop went away */
    break;
int mx, my;
gfx_mouse(&mx, &my);                                 /* pointer, in your surface's pixels */
```

- `gfx_open(w, h)` also opens a window when the desktop is running. Use
  `gfx_open_window()` when the program's window should be smaller than a
  full screen.
- `gfx_windowed()` tells you which case you are in, and `gfx_set_title()`
  renames the window.
- The desktop draws the frame and the pointer, so `gfx_cursor_move()` does
  nothing in a window.
- Mouse events carry `dx`/`dy` as before. `gfx_mouse()` returns the
  position itself, in both modes.
- The close button sends `EV_CLOSE`. A program that ignores it gets
  `SIGTERM` 2 seconds later.
- Keys go to the focused window. Right-clicking a program window offers
  *End program*.

[programs/gfxdemo.c](../programs/gfxdemo.c) and
[rootfs/home/src/window.c](../rootfs/home/src/window.c) work both ways. To
start one from the desktop:

- type `gfxdemo &` in the Terminal (a trailing `&` uses kbash jobs);
- or, in a shell before starting the desktop, `kbash -c "sleep 3; gfxdemo" &`
  then `desktop`.

### How it works

Everything goes through shared memory, `/dev/shm` (see `<kiwi/shm.h>`;
POSIX `shm_open` works too):

- **The registry.** The desktop creates the segment `kiwi.wm`. A program
  claims a slot there with an atomic compare-and-swap.
- **The window.** The program creates `kiwi.win.<pid>`: a `struct wm_client`
  header, an input-event ring, then its pixels. `gfx_flush()` copies the
  back buffer there and bumps a frame counter.
- **The desktop side.** The desktop polls the registry every 20–100 ms. It
  repaints a window when its frame counter changes, and writes pointer and
  key events into the window's ring.
- **Endings.** When either side exits, the other notices through the
  registry or `kill(pid, 0)`: the window closes, or `gfx_poll()` returns -1.

The layout is in [include/kiwi/wm.h](../include/kiwi/wm.h).

## Context menus

Right-click (keyboard: arrows, Enter and Esc work once a menu is open):

| where | menu |
|-------|------|
| desktop background | next background, a few backgrounds, *Backgrounds...*, Terminal, Drivers, Refresh, About |
| title bar or taskbar button | Minimize/Restore, Maximize/Restore size, Close |
| empty taskbar | Drivers, Task Manager |
| inside a window | Whatever the app offers. The Terminal offers *Clear output* and *Run gfxdemo in a window*. |

Apps add their own by setting `win.contextMenu = (x, y) => [{ label, run,
disabled, checked, bold }, null /* separator */, ...]`. Double-clicking a
title bar also maximizes the window.

## Backgrounds

The background is set in `/etc/desktop.conf` (`wallpaper=SPEC`):

| spec | example |
|------|---------|
| `pattern:NAME` | `windows11 grid stripes checker dots sunset kiwi` |
| `color:#RRGGBB` | `color:#008080` |
| `gradient:#TOP,#BOTTOM` | `gradient:#3A4A5C,#151C26` |
| `image:/path.bmp` | 24- or 32-bit uncompressed BMP, scaled to cover the screen |

There are three ways to change it:

- **The `wallpaper` command:** `wallpaper` shows the current one,
  `wallpaper list` lists the choices, and `wallpaper sunset` or
  `wallpaper image:/home/me.bmp` sets one. A running desktop picks up the
  change within a second.
- **The Backgrounds app:** a list with a live preview. Double-click or
  *Apply* to use one.
- **The desktop's right-click menu.**

BMP files placed in `/usr/share/wallpapers` (`rootfs/usr/share/wallpapers`
in the source tree) appear in all the lists. In C, `gfx_wallpaper(surface,
spec)` draws any of these into a surface, and `gfx_load_bmp()` loads an
image.
