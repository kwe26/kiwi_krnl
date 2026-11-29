/*
 * gfx: double-buffered drawing on /dev/fb0 (see include/gfx/gfx.h).
 *
 * Everything draws into a back buffer (anonymous mmap, so the kernel may
 * compress it like any other memory); gfx_flush copies rectangles to the
 * framebuffer and repaints the software cursor on top.
 */
#include <gfx/gfx.h>
#include <kiwi/kiwi.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <signal.h>
#include <errno.h>
#include <kiwi/shm.h>
#include <kiwi/wm.h>
#include <kiwi/gpu.h>

static int fb_fd = -1, in_fd = -1, gpu_fd = -1;
static struct kiwi_fb_info info;
static uint32_t *front;
static gfx_surface screen;
static uint8_t font[4096];
static int font_loaded;
static int cur_x, cur_y, cur_visible = 1;
static int in_timeout = 1 << 30;
static int mouse_x, mouse_y;                    /* tracked for gfx_mouse() */

/* windowed mode: a client of the desktop's window registry */
static struct wm_registry *wm_reg;
static struct wm_client *wm_win;
static int wm_reg_fd = -1, wm_win_fd = -1, wm_slot = -1;
static size_t wm_win_size;
static uint32_t wm_alive_check;

static void *shm_map(const char *name, uint32_t size, int create, int *fd_out, size_t *size_out)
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
    if (got <= 0) {
        close(fd);
        return 0;
    }
    void *p = mmap(0, (size_t)got, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        close(fd);
        return 0;
    }
    *fd_out = fd;
    if (size_out)
        *size_out = (size_t)got;
    return p;
}

static void wm_disconnect(void)
{
    if (wm_reg && wm_slot >= 0) {
        wm_reg->slot[wm_slot].state = WM_SLOT_GONE;
        wm_reg->generation++;
    }
    if (wm_win) munmap(wm_win, wm_win_size);
    if (wm_reg) munmap(wm_reg, sizeof *wm_reg);
    if (wm_win_fd >= 0) close(wm_win_fd);
    if (wm_reg_fd >= 0) close(wm_reg_fd);
    wm_win = 0;
    wm_reg = 0;
    wm_win_fd = wm_reg_fd = wm_slot = -1;
}

/* join the desktop as a window if it is running */
static int wm_connect(int width, int height)
{
    wm_reg = shm_map(WM_REGISTRY, 0, 0, &wm_reg_fd, 0);
    if (!wm_reg)
        return -1;
    if (wm_reg->magic != WM_MAGIC || kill(wm_reg->server_pid, 0) < 0)
        goto fail;
    char name[32];
    snprintf(name, sizeof name, "kiwi.win.%d", getpid());
    wm_win = shm_map(name, WM_CLIENT_PIXELS_OFF + (uint32_t)width * (uint32_t)height * 4, 1,
                     &wm_win_fd, &wm_win_size);
    if (!wm_win)
        goto fail;
    memset(wm_win, 0, sizeof *wm_win);
    wm_win->w = (uint32_t)width;
    wm_win->h = (uint32_t)height;
    wm_win->pixels_off = WM_CLIENT_PIXELS_OFF;
    strlcpy(wm_win->title, program_invocation_short_name, sizeof wm_win->title);
    wm_win->magic = WM_CLIENT_MAGIC;
    for (int i = 0; i < WM_MAX_CLIENTS; i++) {
        uint32_t expect = WM_SLOT_FREE;
        if (__atomic_compare_exchange_n(&wm_reg->slot[i].state, &expect, WM_SLOT_CLAIMED, 0,
                                        __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
            wm_reg->slot[i].pid = getpid();
            strlcpy(wm_reg->slot[i].seg, name, sizeof wm_reg->slot[i].seg);
            wm_reg->slot[i].state = WM_SLOT_LIVE;
            wm_reg->generation++;
            wm_slot = i;
            return 0;
        }
    }
fail:
    wm_disconnect();
    return -1;
}

int gfx_open_window(const char *title, int w, int h)
{
    if (front || wm_win)
        return wm_win ? 0 : -1;
    if (wm_connect(w, h) < 0)
        return -1;
    uint32_t *back = mmap(0, (size_t)w * (size_t)h * 4, PROT_READ | PROT_WRITE,
                          MAP_ANON | MAP_PRIVATE, -1, 0);
    if (back == MAP_FAILED) {
        wm_disconnect();
        return -1;
    }
    screen.w = w;
    screen.h = h;
    screen.stride = w;
    screen.px = back;
    gfx_noclip(&screen);
    gfx_font();
    if (gpu_fd < 0) gpu_fd = open("/dev/gpu0", O_RDWR);
    mouse_x = w / 2;
    mouse_y = h / 2;
    if (title)
        gfx_set_title(title);
    return 0;
}

int gfx_windowed(void)
{
    return wm_win != 0;
}

void gfx_set_title(const char *title)
{
    if (wm_win) {
        strlcpy(wm_win->title, title, sizeof wm_win->title);
        wm_win->frame++;
    }
}

void gfx_mouse(int *x, int *y)
{
    if (wm_win) {
        mouse_x = wm_win->mouse_x;
        mouse_y = wm_win->mouse_y;
    }
    *x = mouse_x;
    *y = mouse_y;
}

#define CUR_W 12
#define CUR_H 19
static const char *const cursor_art =
    "X..........."
    "XX.........."
    "XWX........."
    "XWWX........"
    "XWWWX......."
    "XWWWWX......"
    "XWWWWWX....."
    "XWWWWWWX...."
    "XWWWWWWWX..."
    "XWWWWWWWWX.."
    "XWWWWWWWWWX."
    "XWWWWWWXXXXX"
    "XWWWXWWX...."
    "XWWX.XWWX..."
    "XWX..XWWX..."
    "XX....XWWX.."
    "X.....XWWX.."
    ".......XWWX."
    ".......XXX..";

int gfx_gpu_info(struct kiwi_gpu_info *out)
{
    if (gpu_fd < 0 || !out) return -1;
    return ioctl(gpu_fd, GPU_GET_INFO, out);
}

int gfx_gpu_stats(struct kiwi_gpu_stats *out)
{
    if (gpu_fd < 0 || !out) return -1;
    return ioctl(gpu_fd, GPU_GET_STATS, out);
}

const uint8_t *gfx_font(void)
{
    if (!font_loaded) {
        if (kinfo(KINFO_FONT, 0, font, sizeof font) == (int)sizeof font)
            font_loaded = 1;
    }
    return font;
}

gfx_surface *gfx_screen(void)
{
    return &screen;
}

int gfx_open(int width, int height)
{
    if (front || wm_win)
        return 0;
    if (getenv("GFX_FULLSCREEN") == 0 && gfx_open_window(0, width, height) == 0)
        return 0;
    fb_fd = open("/dev/fb0", O_RDWR);
    if (fb_fd < 0)
        return -1;
    struct kiwi_fb_mode m = { (uint32_t)width, (uint32_t)height, 32 };
    if (ioctl(fb_fd, FB_SET_MODE, &m) < 0 || ioctl(fb_fd, FB_GET_INFO, &info) < 0)
        goto fail;
    front = mmap(0, info.size, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (front == MAP_FAILED)
        goto fail;
    uint32_t *back = mmap(0, info.size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    if (back == MAP_FAILED)
        goto fail;
    screen.w = (int)info.width;
    screen.h = (int)info.height;
    screen.stride = (int)(info.pitch / 4);
    screen.px = back;
    gfx_noclip(&screen);
    in_fd = open("/dev/input", O_RDONLY);
    if (gpu_fd < 0) gpu_fd = open("/dev/gpu0", O_RDWR);
    gfx_font();
    cur_x = mouse_x = screen.w / 2;
    cur_y = mouse_y = screen.h / 2;
    return 0;
fail:
    ioctl(fb_fd, FB_TEXT_MODE, 0);
    close(fb_fd);
    fb_fd = -1;
    front = 0;
    return -1;
}

void gfx_close(void)
{
    if (wm_win) {
        munmap(screen.px, (size_t)screen.w * (size_t)screen.h * 4);
        screen.px = 0;
        wm_disconnect();
        if (gpu_fd >= 0) close(gpu_fd);
        gpu_fd = -1;
        return;
    }
    if (fb_fd < 0)
        return;
    ioctl(fb_fd, FB_TEXT_MODE, 0);
    munmap(front, info.size);
    munmap(screen.px, info.size);
    close(fb_fd);
    if (in_fd >= 0)
        close(in_fd);
    if (gpu_fd >= 0) close(gpu_fd);
    gpu_fd = -1;
    fb_fd = in_fd = -1;
    front = 0;
    screen.px = 0;
}

/* ---- surfaces and clipping ---- */
gfx_surface *gfx_surface_new(int w, int h)
{
    gfx_surface *s = malloc(sizeof *s);
    if (!s)
        return 0;
    s->px = calloc((size_t)w * (size_t)h, 4);
    if (!s->px) {
        free(s);
        return 0;
    }
    s->w = w;
    s->h = h;
    s->stride = w;
    gfx_noclip(s);
    return s;
}

void gfx_surface_free(gfx_surface *s)
{
    if (s) {
        free(s->px);
        free(s);
    }
}

void gfx_noclip(gfx_surface *s)
{
    s->clip = (gfx_rect){ 0, 0, s->w, s->h };
}

void gfx_clip(gfx_surface *s, int x, int y, int w, int h)
{
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > s->w) x1 = s->w;
    if (y1 > s->h) y1 = s->h;
    s->clip = (gfx_rect){ x, y, x1 > x ? x1 - x : 0, y1 > y ? y1 - y : 0 };
}

/* intersect a rectangle with the clip; returns 0 if empty */
static int clip_rect(const gfx_surface *s, int *x, int *y, int *w, int *h)
{
    int x0 = *x, y0 = *y, x1 = *x + *w, y1 = *y + *h;
    if (x0 < s->clip.x) x0 = s->clip.x;
    if (y0 < s->clip.y) y0 = s->clip.y;
    if (x1 > s->clip.x + s->clip.w) x1 = s->clip.x + s->clip.w;
    if (y1 > s->clip.y + s->clip.h) y1 = s->clip.y + s->clip.h;
    if (x1 <= x0 || y1 <= y0)
        return 0;
    *x = x0;
    *y = y0;
    *w = x1 - x0;
    *h = y1 - y0;
    return 1;
}

/* ---- primitives ---- */
void gfx_pixel(gfx_surface *s, int x, int y, gfx_color c)
{
    if (x >= s->clip.x && y >= s->clip.y && x < s->clip.x + s->clip.w && y < s->clip.y + s->clip.h)
        s->px[y * s->stride + x] = c;
}

void gfx_fill(gfx_surface *s, int x, int y, int w, int h, gfx_color c)
{
    if (!clip_rect(s, &x, &y, &w, &h))
        return;
    for (int j = 0; j < h; j++) {
        uint32_t *row = s->px + (y + j) * s->stride + x;
        for (int i = 0; i < w; i++)
            row[i] = c;
    }
}

int gfx_gpu_driver_pid(void)
{
    if (gpu_fd >= 0) return ioctl(gpu_fd, GPU_DRIVER_PID, 0);
    int fd = open("/dev/gpu0", O_RDWR);
    if (fd < 0) return 0;
    int pid = ioctl(fd, GPU_DRIVER_PID, 0);
    close(fd);
    return pid;
}

int gfx_gpu_driver_active(void)
{
    return gfx_gpu_driver_pid() > 0;
}

int gfx_gpu_control(int cmd)
{
    if (gpu_fd >= 0) return ioctl(gpu_fd, GPU_CONTROL, (uint32_t)cmd);
    int fd = open("/dev/gpu0", O_RDWR);
    if (fd < 0) return -1;
    int r = ioctl(fd, GPU_CONTROL, (uint32_t)cmd);
    close(fd);
    return r;
}

int gfx_gpu_gl_draw(gfx_surface *s, struct kiwi_gpu_gl_vert *verts, uint32_t nverts, uint32_t flags)
{
    if (!s || !s->px || !verts || nverts < 3) return -1;
    int fd = gpu_fd >= 0 ? gpu_fd : open("/dev/gpu0", O_RDWR);
    if (fd < 0) return -1;
    struct kiwi_gpu_gl gl = { s->px, (uint32_t)s->stride, (uint32_t)s->w, (uint32_t)s->h, nverts, flags, verts };
    int r = ioctl(fd, GPU_GL_DRAW, &gl);
    if (gpu_fd < 0) close(fd);
    return r;
}

int gfx_gpu_backdrop(gfx_surface *s, gfx_color top, gfx_color bottom)
{
    if (!s || gpu_fd < 0) return -1;
    struct kiwi_gpu_backdrop b = { s->px, s->w, s->h, s->stride, top, bottom };
    return ioctl(gpu_fd, GPU_BACKDROP, &b);
}

void gfx_blend(gfx_surface *s, int x, int y, int w, int h, gfx_color c, int alpha)
{
    /* Modern source-over effects are offloaded to gpud; stopping GPU removes them. */
    if (!s || !s->px || alpha <= 0 || w <= 0 || h <= 0 || !gfx_gpu_driver_active()) return;
    if (!clip_rect(s, &x, &y, &w, &h)) return;
    if (alpha > 255) alpha = 255;
    if (gpu_fd < 0) return;
    struct kiwi_gpu_fill fill; memset(&fill, 0, sizeof fill);
    fill.px = s->px; fill.stride = (uint32_t)s->stride; fill.x = x; fill.y = y; fill.w = w; fill.h = h;
    fill.color = c; fill.alpha = (uint32_t)alpha;
    (void)ioctl(gpu_fd, GPU_FILL, &fill);
}

void gfx_round_blend(gfx_surface *s, int x, int y, int w, int h, gfx_color c, int alpha, int radius)
{
    if (!s || !s->px || w <= 0 || h <= 0 || alpha <= 0 || !gfx_gpu_driver_active()) return;
    int cx = x, cy = y, cw = w, ch = h;
    if (!clip_rect(s, &cx, &cy, &cw, &ch)) return;
    if (alpha > 255) alpha = 255;
    if (gpu_fd < 0) return;
    struct kiwi_gpu_round_blend fill; memset(&fill, 0, sizeof fill);
    fill.px = s->px; fill.stride = (uint32_t)s->stride; fill.x = cx; fill.y = cy; fill.w = cw; fill.h = ch;
    fill.color = c; fill.alpha = (uint32_t)alpha; fill.radius = radius;
    (void)ioctl(gpu_fd, GPU_ROUND_BLEND, &fill);
}

void gfx_round_frame(gfx_surface *s, int x, int y, int w, int h, gfx_color c, int radius)
{
    if (!s || !s->px || w <= 0 || h <= 0 || !gfx_gpu_driver_active()) return;
    int cx = x, cy = y, cw = w, ch = h;
    if (!clip_rect(s, &cx, &cy, &cw, &ch)) return;
    if (gpu_fd < 0) return;
    struct kiwi_gpu_round_frame frame; memset(&frame, 0, sizeof frame);
    frame.px = s->px; frame.stride = (uint32_t)s->stride; frame.x = cx; frame.y = cy; frame.w = cw; frame.h = ch;
    frame.color = c; frame.radius = radius;
    (void)ioctl(gpu_fd, GPU_ROUND_FRAME, &frame);
}

void gfx_blur(gfx_surface *s, int x, int y, int w, int h, int radius)
{
    if (!s || !s->px || w <= 0 || h <= 0 || !gfx_gpu_driver_active()) return;
    if (!clip_rect(s, &x, &y, &w, &h)) return;
    if (radius < 1) radius = 1; if (radius > 16) radius = 16;
    if (gpu_fd < 0) return;
    struct kiwi_gpu_blur b; memset(&b, 0, sizeof b);
    b.px = s->px; b.stride = (uint32_t)s->stride; b.x = x; b.y = y; b.w = w; b.h = h; b.radius = radius;
    (void)ioctl(gpu_fd, GPU_BLUR, &b);
}

void gfx_round_blur(gfx_surface *s, int x, int y, int w, int h, int radius, int corner_radius)
{
    if (!s || !s->px || w <= 0 || h <= 0 || !gfx_gpu_driver_active()) return;
    int cx = x, cy = y, cw = w, ch = h;
    if (!clip_rect(s, &cx, &cy, &cw, &ch)) return;
    if (radius < 1) radius = 1; if (radius > 16) radius = 16;
    if (gpu_fd < 0) return;
    struct kiwi_gpu_round_blur blur; memset(&blur, 0, sizeof blur);
    blur.px = s->px; blur.stride = (uint32_t)s->stride; blur.x = cx; blur.y = cy; blur.w = cw; blur.h = ch;
    blur.radius = radius; blur.corner_radius = corner_radius;
    (void)ioctl(gpu_fd, GPU_ROUND_BLUR, &blur);
}

void gfx_hline(gfx_surface *s, int x, int y, int w, gfx_color c) { gfx_fill(s, x, y, w, 1, c); }
void gfx_vline(gfx_surface *s, int x, int y, int h, gfx_color c) { gfx_fill(s, x, y, 1, h, c); }

void gfx_frame(gfx_surface *s, int x, int y, int w, int h, gfx_color c)
{
    gfx_hline(s, x, y, w, c);
    gfx_hline(s, x, y + h - 1, w, c);
    gfx_vline(s, x, y, h, c);
    gfx_vline(s, x + w - 1, y, h, c);
}

void gfx_line(gfx_surface *s, int x0, int y0, int x1, int y1, gfx_color c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pixel(s, x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static gfx_color mix(gfx_color a, gfx_color b, int t, int n)
{
    int r = (int)((a >> 16) & 255) + (((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t) / n;
    int g = (int)((a >> 8) & 255) + (((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t) / n;
    int bl = (int)(a & 255) + (((int)(b & 255) - (int)(a & 255)) * t) / n;
    return (gfx_color)(r << 16 | g << 8 | bl);
}

/* horizontal gradient a -> b */
void gfx_gradient(gfx_surface *s, int x, int y, int w, int h, gfx_color a, gfx_color b)
{
    for (int i = 0; i < w; i++)
        gfx_fill(s, x + i, y, 1, h, mix(a, b, i, w > 1 ? w - 1 : 1));
}

/* checkerboard of two colors (classic scroll track / disabled look) */
void gfx_dither(gfx_surface *s, int x, int y, int w, int h, gfx_color a, gfx_color b)
{
    int x0 = x, y0 = y;
    if (!clip_rect(s, &x, &y, &w, &h))
        return;
    for (int j = 0; j < h; j++) {
        uint32_t *row = s->px + (y + j) * s->stride + x;
        for (int i = 0; i < w; i++)
            row[i] = ((x + i - x0 + y + j - y0) & 1) ? b : a;
    }
}

void gfx_blit(gfx_surface *dst, int dx, int dy, const gfx_surface *src, int sx, int sy, int w, int h)
{
    int x = dx, y = dy;
    if (!clip_rect(dst, &x, &y, &w, &h))
        return;
    sx += x - dx;
    sy += y - dy;
    for (int j = 0; j < h; j++) {
        if (sy + j < 0 || sy + j >= src->h)
            continue;
        memcpy(dst->px + (y + j) * dst->stride + x, src->px + (sy + j) * src->stride + sx, (size_t)w * 4);
    }
}

void gfx_bitmap(gfx_surface *s, int x, int y, int w, int h, const char *art, const gfx_color *pal)
{
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            char c = art[j * w + i];
            if (!c)
                return;
            int idx = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (idx >= 0)
                gfx_pixel(s, x + i, y + j, pal[idx]);
        }
    }
}

/* ---- text ---- */
static int next_glyph(const unsigned char **p)
{
    const unsigned char *s = *p;
    int c = *s++;
    if (c >= 0x80) {                    /* UTF-8: skip the sequence, show '?' */
        while ((*s & 0xC0) == 0x80)
            s++;
        c = '?';
    }
    *p = s;
    return c;
}

int gfx_text_width(const char *str)
{
    int n = 0;
    const unsigned char *p = (const unsigned char *)str;
    while (*p) {
        next_glyph(&p);
        n++;
    }
    return n * GFX_FONT_W;
}

void gfx_text(gfx_surface *s, int x, int y, const char *str, gfx_color fg, int32_t bg, int flags)
{
    const uint8_t *f = gfx_font();
    const unsigned char *p = (const unsigned char *)str;
    while (*p) {
        int c = next_glyph(&p);
        if (bg >= 0)
            gfx_fill(s, x, y, GFX_FONT_W, GFX_FONT_H, (gfx_color)bg);
        if (x + GFX_FONT_W + 1 > s->clip.x && x < s->clip.x + s->clip.w &&
            y + GFX_FONT_H > s->clip.y && y < s->clip.y + s->clip.h) {
            for (int r = 0; r < GFX_FONT_H; r++) {
                uint8_t bits = f[c * 16 + r];
                if ((flags & GFX_UNDERLINE) && r == GFX_FONT_H - 2)
                    bits = 0xFF;
                for (int b = 0; b < 8; b++) {
                    if (bits & (0x80 >> b)) {
                        gfx_pixel(s, x + b, y + r, fg);
                        if (flags & GFX_BOLD)
                            gfx_pixel(s, x + b + 1, y + r, fg);
                    }
                }
            }
        }
        x += GFX_FONT_W;
    }
}

/* ---- presenting and the cursor ---- */
static void draw_cursor(void)
{
    if (!cur_visible || !front)
        return;
    for (int j = 0; j < CUR_H; j++) {
        int y = cur_y + j;
        if (y < 0 || y >= screen.h)
            continue;
        for (int i = 0; i < CUR_W; i++) {
            int x = cur_x + i;
            char c = cursor_art[j * CUR_W + i];
            if (x < 0 || x >= screen.w || c == '.')
                continue;
            front[y * (int)(info.pitch / 4) + x] = c == 'X' ? 0x000000 : 0xFFFFFF;
        }
    }
}

static void copy_out(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > screen.w) w = screen.w - x;
    if (y + h > screen.h) h = screen.h - y;
    if (w <= 0 || h <= 0 || !front)
        return;
    int fstride = (int)(info.pitch / 4);
    for (int j = 0; j < h; j++)
        memcpy(front + (y + j) * fstride + x, screen.px + (y + j) * screen.stride + x, (size_t)w * 4);
}

void gfx_flush(int x, int y, int w, int h)
{
    if (wm_win) {
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > screen.w) w = screen.w - x;
        if (y + h > screen.h) h = screen.h - y;
        uint32_t *dst = (uint32_t *)((char *)wm_win + wm_win->pixels_off);
        for (int j = 0; j < h; j++)
            memcpy(dst + (y + j) * screen.w + x, screen.px + (y + j) * screen.stride + x, (size_t)w * 4);
        wm_win->frame++;
        return;
    }
    copy_out(x, y, w, h);
    if (cur_x < x + w && cur_x + CUR_W > x && cur_y < y + h && cur_y + CUR_H > y)
        draw_cursor();
}

void gfx_flush_all(void)
{
    gfx_flush(0, 0, screen.w, screen.h);
}

void gfx_cursor_move(int x, int y)
{
    if (wm_win || (x == cur_x && y == cur_y))
        return;                                 /* the desktop draws the pointer */
    int ox = cur_x, oy = cur_y;
    cur_x = x;
    cur_y = y;
    copy_out(ox, oy, CUR_W, CUR_H);              /* erase: restore from the back buffer */
    draw_cursor();
}

void gfx_cursor_show(int visible)
{
    if (wm_win)
        return;
    cur_visible = visible;
    if (visible)
        draw_cursor();
    else
        copy_out(cur_x, cur_y, CUR_W, CUR_H);
}

/* ---- input ---- */
static int wm_poll(gfx_event *ev, int timeout_ms)
{
    uint32_t start = kiwi_uptime_ms();
    for (;;) {
        if (wm_win->ev_tail != wm_win->ev_head) {
            *ev = wm_win->ev[wm_win->ev_tail % WM_EVQ];
            wm_win->ev_tail++;
            if (ev->type == EV_MOUSE) {
                mouse_x = wm_win->mouse_x;
                mouse_y = wm_win->mouse_y;
            }
            return 1;
        }
        uint32_t now = kiwi_uptime_ms();
        if (now - wm_alive_check > 500) {           /* is the desktop still there? */
            wm_alive_check = now;
            if (kill(wm_reg->server_pid, 0) < 0 || wm_reg->slot[wm_slot].state != WM_SLOT_LIVE)
                return -1;
        }
        if (timeout_ms == 0 || (timeout_ms > 0 && (int)(now - start) >= timeout_ms))
            return 0;
        kiwi_sleep_ms(8);
    }
}

int gfx_poll(gfx_event *ev, int timeout_ms)
{
    if (wm_win)
        return wm_poll(ev, timeout_ms);
    if (in_fd < 0)
        return -1;
    int kt = timeout_ms < 0 ? 0 : timeout_ms == 0 ? -1 : timeout_ms;
    if (kt != in_timeout) {
        ioctl(in_fd, INPUT_SET_TIMEOUT, kt);
        in_timeout = kt;
    }
    ssize_t r = read(in_fd, ev, sizeof *ev);
    if (r < 0)
        return -1;
    if (r == (ssize_t)sizeof *ev && ev->type == EV_MOUSE) {
        mouse_x += ev->dx;
        mouse_y += ev->dy;
        if (mouse_x < 0) mouse_x = 0;
        if (mouse_y < 0) mouse_y = 0;
        if (mouse_x >= screen.w) mouse_x = screen.w - 1;
        if (mouse_y >= screen.h) mouse_y = screen.h - 1;
    }
    return r == (ssize_t)sizeof *ev;
}
