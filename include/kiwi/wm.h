/*
 * <kiwi/wm.h> - the window protocol between the desktop and graphics
 * programs, all in shared memory (/dev/shm).
 *
 * While the desktop runs, it owns the registry segment "kiwi.wm".  A
 * graphics program (libgfx: gfx_open_window or gfx_open) claims a slot
 * there and draws into its own segment "kiwi.win.<pid>": a struct
 * wm_client header, an input-event ring the desktop fills, then the
 * pixels.  The desktop shows it as a normal window and forwards input.
 *
 * No locks: each field has one writer.  Counters (frame, generation) are
 * bumped after the data they announce is complete.
 */
#ifndef _KIWI_WM_H
#define _KIWI_WM_H
#include <stdint.h>
#include <kiwi/input.h>

/* ---------------------------------------------------------- clients */
#define WM_REGISTRY      "kiwi.wm"
#define WM_MAGIC         0x314D574Bu     /* "KWM1" */
#define WM_CLIENT_MAGIC  0x3143574Bu     /* "KWC1" */
#define WM_MAX_CLIENTS   16
#define WM_EVQ           128

enum { WM_SLOT_FREE, WM_SLOT_CLAIMED, WM_SLOT_LIVE, WM_SLOT_GONE };

struct wm_slot {
    volatile uint32_t state;        /* WM_SLOT_*; claimed with cmpxchg */
    int32_t  pid;
    char     seg[32];               /* the client's segment */
};

struct wm_registry {
    uint32_t magic;
    int32_t  server_pid;            /* the desktop */
    uint32_t screen_w, screen_h;
    volatile uint32_t generation;   /* clients bump after changing a slot */
    struct wm_slot slot[WM_MAX_CLIENTS];
};

/* flags, written by the desktop */
#define WMC_FOCUSED      1
#define WMC_CLOSE        2          /* the user asked the window to close */

struct wm_client {
    uint32_t magic;
    uint32_t w, h;                  /* surface size in pixels (stride = w) */
    uint32_t pixels_off;            /* byte offset of the pixels */
    char     title[64];
    volatile uint32_t frame;        /* client: bumped after each flush */
    volatile uint32_t flags;        /* desktop: WMC_* */
    volatile int32_t  mouse_x, mouse_y;   /* desktop: pointer, surface coordinates */
    volatile uint32_t buttons;
    volatile uint32_t ev_head;      /* desktop writes events here... */
    volatile uint32_t ev_tail;      /* ...the client consumes from here */
    struct kiwi_input_event ev[WM_EVQ];
};
#define WM_CLIENT_PIXELS_OFF  4096u /* header page, then pixels */

/* EV_CLOSE (in <kiwi/input.h>): the window's close button was clicked */

#endif
