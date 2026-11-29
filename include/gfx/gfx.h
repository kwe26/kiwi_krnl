/*
 * Kiwi graphics: a double-buffered framebuffer with clipped 2D drawing,
 * the VGA BIOS 8x16 font, a software mouse cursor and input events.
 *
 *   gfx_open(800, 600);
 *   gfx_surface *s = gfx_screen();
 *   gfx_fill(s, 0, 0, s->w, s->h, UI_DESKTOP);
 *   gfx_text(s, 10, 10, "Hello", GFX_WHITE, GFX_TRANSPARENT, 0);
 *   gfx_flush_all();
 *   gfx_event ev;
 *   while (gfx_poll(&ev, 1000) >= 0) ...
 *   gfx_close();
 */
#ifndef _GFX_GFX_H
#define _GFX_GFX_H
#include <sys/cdefs.h>

#include <stdint.h>
#include <kiwi/input.h>
#include <kiwi/gpu.h>
#include <gfx/colors.h>
__BEGIN_DECLS

typedef uint32_t gfx_color;              /* 0xRRGGBB; alpha is passed separately */
#define GFX_TRANSPARENT (-1)

typedef struct { int x, y, w, h; } gfx_rect;

typedef struct gfx_surface {
    int w, h;
    int stride;                          /* pixels per row */
    uint32_t *px;
    gfx_rect clip;
} gfx_surface;

typedef struct kiwi_input_event gfx_event;

/* ---- display ---- */
int          gfx_open(int width, int height);   /* 0 on success */
void         gfx_close(void);                   /* back to the text console */
gfx_surface *gfx_screen(void);                  /* the back buffer */
void         gfx_flush(int x, int y, int w, int h);   /* back buffer -> screen */
void         gfx_flush_all(void);

/* ---- surfaces and clipping ---- */
gfx_surface *gfx_surface_new(int w, int h);
void         gfx_surface_free(gfx_surface *s);
void         gfx_clip(gfx_surface *s, int x, int y, int w, int h);
void         gfx_noclip(gfx_surface *s);

/* ---- primitives ---- */
void gfx_pixel(gfx_surface *s, int x, int y, gfx_color c);
void gfx_fill(gfx_surface *s, int x, int y, int w, int h, gfx_color c);
/* Source-over alpha blending. alpha is 0 (transparent) .. 255 (opaque). */
void gfx_blend(gfx_surface *s, int x, int y, int w, int h, gfx_color c, int alpha);
void gfx_round_blend(gfx_surface *s, int x, int y, int w, int h, gfx_color c, int alpha, int radius);
void gfx_round_frame(gfx_surface *s, int x, int y, int w, int h, gfx_color c, int radius);
/* DWM-style box blur. Rectangle is modified in place; rounded variant leaves
   pixels outside the rounded mask untouched. Requires the gpud GPU driver;
   all modern source-over/blur operations are offloaded to /dev/gpu0 and are
   no-ops when gpud is stopped. Classic gfx_fill/gfx_frame/gfx_bevel remain. */
void gfx_blur(gfx_surface *s, int x, int y, int w, int h, int radius);
void gfx_round_blur(gfx_surface *s, int x, int y, int w, int h, int radius, int corner_radius);
void gfx_hline(gfx_surface *s, int x, int y, int w, gfx_color c);
void gfx_vline(gfx_surface *s, int x, int y, int h, gfx_color c);
void gfx_frame(gfx_surface *s, int x, int y, int w, int h, gfx_color c);   /* outline */
void gfx_line(gfx_surface *s, int x0, int y0, int x1, int y1, gfx_color c);
void gfx_gradient(gfx_surface *s, int x, int y, int w, int h, gfx_color a, gfx_color b);
void gfx_dither(gfx_surface *s, int x, int y, int w, int h, gfx_color a, gfx_color b);
void gfx_blit(gfx_surface *dst, int dx, int dy, const gfx_surface *src,
              int sx, int sy, int w, int h);
/* ASCII-art bitmap: '0'-'9','a'-'f' index the palette, '.' / ' ' are transparent */
void gfx_bitmap(gfx_surface *s, int x, int y, int w, int h, const char *art,
                const gfx_color *palette);

/* ---- text (VGA 8x16 font) ---- */
#define GFX_FONT_W 8
#define GFX_FONT_H 16
#define GFX_BOLD      1
#define GFX_UNDERLINE 2
void           gfx_text(gfx_surface *s, int x, int y, const char *str, gfx_color fg,
                        int32_t bg, int flags);
int            gfx_text_width(const char *str);
int            gfx_gpu_driver_pid(void);
int            gfx_gpu_backdrop(gfx_surface *s, gfx_color top, gfx_color bottom);
int            gfx_gpu_driver_active(void);       /* gpud running and /dev/gpu0 open */
int            gfx_gpu_control(int cmd);          /* 0=stop, 1=start, 2=crash */
int            gfx_gpu_gl_draw(gfx_surface *s, struct kiwi_gpu_gl_vert *verts,
                               uint32_t nverts, uint32_t flags);
int            gfx_gpu_info(struct kiwi_gpu_info *out);
int            gfx_gpu_stats(struct kiwi_gpu_stats *out);
void           gfx_gl_clear(gfx_surface *s, gfx_color col);
void           gfx_gl_begin(int mode);
void           gfx_gl_color(int r, int g, int b);
void           gfx_gl_vertex(int x, int y, int z);
void           gfx_gl_end(gfx_surface *s);
const char    *gfx_gl_info(void);
const uint8_t *gfx_font(void);

/* ---- mouse cursor (drawn on the screen, never in the back buffer) ---- */
void gfx_cursor_move(int x, int y);
void gfx_cursor_show(int visible);

/* ---- windows: when the desktop is running, gfx_open() gives the program
   a window there instead of the whole screen (see <kiwi/wm.h>) ---- */
int  gfx_open_window(const char *title, int w, int h);   /* a w x h window on the desktop;
                                                   -1 if no desktop runs (use gfx_open) */
int  gfx_windowed(void);                        /* 1 inside the desktop */
void gfx_set_title(const char *title);          /* window title (default: program name) */
void gfx_mouse(int *x, int *y);                 /* pointer position in screen/surface pixels */

/* ---- wallpapers (also used by the desktop) ----
   spec: "color:#RRGGBB"  "gradient:#RRGGBB,#RRGGBB"  "pattern:NAME"
         (windows11, grid, stripes, checker, dots, sunset, kiwi)  "image:/path.bmp"
   Returns -1 (and paints the modern fallback background) if unusable. */
int  gfx_wallpaper(gfx_surface *s, const char *spec);
const char *const *gfx_wallpaper_patterns(void);
gfx_surface *gfx_load_bmp(const char *path);    /* 24/32-bit uncompressed BMP */
gfx_surface *gfx_load_png(const char *path);    /* 8-bit PNG (Gray/RGB/RGBA/Indexed) */
int          gfx_draw_png(gfx_surface *s, const char *path, int x, int y, int w, int h);

/* ---- input ---- */
int gfx_poll(gfx_event *ev, int timeout_ms);    /* 1 = event, 0 = timeout, -1 = error */

__END_DECLS
#endif
