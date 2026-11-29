/*
 * The window-server half of the 'gfx' module (see <kiwi/wm.h>):
 *
 *   gfx.wmServe()                         accept client windows (libgfx programs)
 *   gfx.wmPoll() -> [client...]           new, changed and finished clients
 *   gfx.wmBlit(slot, x, y)                draw a client's pixels
 *   gfx.wmSend(slot, ev) / wmMouse / wmFlags / wmRelease
 */
#include "quickjs.h"

#ifndef KJS_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <gfx/gfx.h>
#include <kiwi/kiwi.h>
#include <kiwi/shm.h>
#include <kiwi/wm.h>


static void *map_seg(const char *name, uint32_t size, int create, int *fd_out, uint32_t *size_out)
{
    int fd = open("/dev/shm", O_RDWR);
    if (fd < 0)
        return 0;
    struct kiwi_shm_open o;
    memset(&o, 0, sizeof o);
    strlcpy(o.name, name, sizeof o.name);
    o.size = size;
    o.flags = create ? SHM_CREATE : 0;
    int got = ioctl(fd, SHM_OPEN, &o);
    void *p = got > 0 ? mmap(0, (size_t)got, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (p == MAP_FAILED) {
        close(fd);
        return 0;
    }
    *fd_out = fd;
    if (size_out)
        *size_out = (uint32_t)got;
    return p;
}

static int I(JSContext *ctx, JSValueConst v, int def)
{
    int32_t x = def;
    if (!JS_IsUndefined(v))
        JS_ToInt32(ctx, &x, v);
    return x;
}

static int P(JSContext *ctx, JSValueConst o, const char *k, int def)
{
    JSValue v = JS_GetPropertyStr(ctx, o, k);
    int r = I(ctx, v, def);
    JS_FreeValue(ctx, v);
    return r;
}

static void PS(JSContext *ctx, JSValueConst o, const char *k, char *dst, size_t n)
{
    JSValue v = JS_GetPropertyStr(ctx, o, k);
    dst[0] = 0;
    if (!JS_IsUndefined(v)) {
        const char *s = JS_ToCString(ctx, v);
        if (s) {
            strlcpy(dst, s, n);
            JS_FreeCString(ctx, s);
        }
    }
    JS_FreeValue(ctx, v);
}

/* ---- client windows ---- */
static struct wm_registry *reg;
static int reg_fd = -1;
static struct client { struct wm_client *c; int fd; uint32_t size; int32_t lx, ly; } clients[WM_MAX_CLIENTS];

static JSValue w_wmServe(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    if (!reg) {
        reg = map_seg(WM_REGISTRY, sizeof *reg, 1, &reg_fd, 0);
        if (!reg)
            return JS_FALSE;
        memset(reg, 0, sizeof *reg);
        reg->server_pid = getpid();
        gfx_surface *scr = gfx_screen();
        reg->screen_w = (uint32_t)scr->w;
        reg->screen_h = (uint32_t)scr->h;
        reg->magic = WM_MAGIC;
    }
    return JS_TRUE;
}

static void client_detach(int i)
{
    if (clients[i].c) {
        munmap(clients[i].c, clients[i].size);
        close(clients[i].fd);
    }
    memset(&clients[i], 0, sizeof clients[i]);
}

/* every live or finished client: { slot, pid, title, w, h, frame, seg, pixOff, gone } */
static JSValue w_wmPoll(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    JSValue arr = JS_NewArray(ctx);
    if (!reg)
        return arr;
    uint32_t n = 0;
    for (int i = 0; i < WM_MAX_CLIENTS; i++) {
        struct wm_slot *sl = &reg->slot[i];
        uint32_t st = sl->state;
        if (st != WM_SLOT_LIVE && st != WM_SLOT_GONE)
            continue;
        int gone = st == WM_SLOT_GONE || kill(sl->pid, 0) < 0;
        if (!gone && !clients[i].c) {
            clients[i].c = map_seg(sl->seg, 0, 0, &clients[i].fd, &clients[i].size);
            if (clients[i].c && (clients[i].c->magic != WM_CLIENT_MAGIC ||
                                 clients[i].c->pixels_off + clients[i].c->w * clients[i].c->h * 4 > clients[i].size))
                client_detach(i);
            if (!clients[i].c)
                continue;
        }
        struct wm_client *c = clients[i].c;
        JSValue o = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, o, "slot", JS_NewInt32(ctx, i));
        JS_SetPropertyStr(ctx, o, "pid", JS_NewInt32(ctx, sl->pid));
        JS_SetPropertyStr(ctx, o, "gone", JS_NewBool(ctx, gone));
        JS_SetPropertyStr(ctx, o, "seg", JS_NewString(ctx, sl->seg));
        if (c) {
            char title[64];
            memcpy(title, c->title, sizeof title);
            title[63] = 0;
            JS_SetPropertyStr(ctx, o, "title", JS_NewString(ctx, title));
            JS_SetPropertyStr(ctx, o, "w", JS_NewInt32(ctx, (int)c->w));
            JS_SetPropertyStr(ctx, o, "h", JS_NewInt32(ctx, (int)c->h));
            JS_SetPropertyStr(ctx, o, "frame", JS_NewInt64(ctx, c->frame));
            JS_SetPropertyStr(ctx, o, "pixOff", JS_NewInt32(ctx, (int)c->pixels_off));
        }
        JS_SetPropertyUint32(ctx, arr, n++, o);
    }
    return arr;
}

static struct wm_client *client_of(JSContext *ctx, JSValueConst v)
{
    int i = I(ctx, v, -1);
    return i >= 0 && i < WM_MAX_CLIENTS ? clients[i].c : 0;
}

static JSValue w_wmBlit(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    struct wm_client *c = client_of(ctx, argv[0]);
    if (!c)
        return JS_UNDEFINED;
    gfx_surface src = { (int)c->w, (int)c->h, (int)c->w, (uint32_t *)((char *)c + c->pixels_off),
                        { 0, 0, (int)c->w, (int)c->h } };
    gfx_surface *dst = gfx_screen();
    gfx_blit(dst, I(ctx, argv[1], 0), I(ctx, argv[2], 0), &src, 0, 0, src.w, src.h);
    return JS_UNDEFINED;
}

static void push(struct wm_client *c, const struct kiwi_input_event *ev)
{
    if (c->ev_head - c->ev_tail >= WM_EVQ)
        return;                                  /* client is not reading: drop */
    c->ev[c->ev_head % WM_EVQ] = *ev;
    c->ev_head++;
}

/* wmSend(slot, { type: 'key'|'close', code, down, mods, ch }) */
static JSValue w_wmSend(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    struct wm_client *c = client_of(ctx, argv[0]);
    if (!c || argc < 2)
        return JS_UNDEFINED;
    struct kiwi_input_event ev;
    memset(&ev, 0, sizeof ev);
    ev.time_ms = kiwi_uptime_ms();
    char type[16];
    PS(ctx, argv[1], "type", type, sizeof type);
    if (!strcmp(type, "close")) {
        ev.type = EV_CLOSE;
        c->flags |= WMC_CLOSE;
    } else {
        ev.type = EV_KEY;
        ev.code = (uint16_t)P(ctx, argv[1], "code", 0);
        ev.value = P(ctx, argv[1], "down", 0) ? 1 : 0;
        ev.buttons = (uint32_t)P(ctx, argv[1], "mods", 0);
        ev.ch = (uint32_t)P(ctx, argv[1], "ch", 0);
    }
    push(c, &ev);
    return JS_UNDEFINED;
}

/* wmMouse(slot, x, y, buttons): pointer in surface coordinates */
static JSValue w_wmMouse(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    int i = I(ctx, argv[0], -1);
    struct wm_client *c = client_of(ctx, argv[0]);
    if (!c)
        return JS_UNDEFINED;
    int x = I(ctx, argv[1], 0), y = I(ctx, argv[2], 0);
    uint32_t b = (uint32_t)I(ctx, argv[3], 0);
    struct kiwi_input_event ev;
    memset(&ev, 0, sizeof ev);
    ev.time_ms = kiwi_uptime_ms();
    ev.type = EV_MOUSE;
    ev.dx = x - clients[i].lx;
    ev.dy = y - clients[i].ly;
    ev.buttons = b;
    clients[i].lx = x;
    clients[i].ly = y;
    c->mouse_x = x;
    c->mouse_y = y;
    c->buttons = b;
    push(c, &ev);
    return JS_UNDEFINED;
}

static JSValue w_wmFlags(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    struct wm_client *c = client_of(ctx, argv[0]);
    if (c)
        c->flags = (uint32_t)I(ctx, argv[1], 0);
    return JS_UNDEFINED;
}

static JSValue w_wmRelease(JSContext *ctx, JSValueConst this, int argc, JSValueConst *argv)
{
    int i = I(ctx, argv[0], -1);
    if (reg && i >= 0 && i < WM_MAX_CLIENTS) {
        client_detach(i);
        reg->slot[i].state = WM_SLOT_FREE;
    }
    return JS_UNDEFINED;
}

const JSCFunctionListEntry gfxwm_funcs[] = {
    JS_CFUNC_DEF("wmServe", 0, w_wmServe),
    JS_CFUNC_DEF("wmPoll", 0, w_wmPoll),
    JS_CFUNC_DEF("wmBlit", 3, w_wmBlit),
    JS_CFUNC_DEF("wmSend", 2, w_wmSend),
    JS_CFUNC_DEF("wmMouse", 4, w_wmMouse),
    JS_CFUNC_DEF("wmFlags", 2, w_wmFlags),
    JS_CFUNC_DEF("wmRelease", 1, w_wmRelease),
    JS_PROP_INT32_DEF("WMC_FOCUSED", WMC_FOCUSED, 0),
};
const int gfxwm_count = sizeof gfxwm_funcs / sizeof gfxwm_funcs[0];
#endif
