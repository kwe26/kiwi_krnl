/* KiwiGL: OpenGL 1.x subset.
 * On x86_64 GPUdX64: full hardware-accelerated Z-buffer + Gouraud shading via GPU_GL_DRAW.
 * On i686 fallback: partial flat-shaded 2D/3D triangle rasterizer (no Z-buffer or Gouraud). */
#include <gfx/gfx.h>
#include <string.h>

#define GL_MAX_VERTS 512
static struct kiwi_gpu_gl_vert gl_verts[GL_MAX_VERTS];
static uint32_t gl_nverts;
static uint32_t gl_cur_col = 0xffffff;
static int gl_mode;
static int gl_clear_z = 1;

static void sw_flat_tri(gfx_surface *s, const struct kiwi_gpu_gl_vert *a,
                        const struct kiwi_gpu_gl_vert *b, const struct kiwi_gpu_gl_vert *c)
{
    int minx = a->x < b->x ? (a->x < c->x ? a->x : c->x) : (b->x < c->x ? b->x : c->x);
    int maxx = a->x > b->x ? (a->x > c->x ? a->x : c->x) : (b->x > c->x ? b->x : c->x);
    int miny = a->y < b->y ? (a->y < c->y ? a->y : c->y) : (b->y < c->y ? b->y : c->y);
    int maxy = a->y > b->y ? (a->y > c->y ? a->y : c->y) : (b->y > c->y ? b->y : c->y);
    if (minx < s->clip.x) minx = s->clip.x;
    if (miny < s->clip.y) miny = s->clip.y;
    if (maxx >= s->clip.x + s->clip.w) maxx = s->clip.x + s->clip.w - 1;
    if (maxy >= s->clip.y + s->clip.h) maxy = s->clip.y + s->clip.h - 1;
    long area = (long)(b->x - a->x) * (c->y - a->y) - (long)(b->y - a->y) * (c->x - a->x);
    if (area == 0) return;
    if (area < 0) { const struct kiwi_gpu_gl_vert *t = b; b = c; c = t; }
    uint32_t col = a->color & 0xffffffu;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            long w0 = (long)(c->x - b->x) * (y - b->y) - (long)(c->y - b->y) * (x - b->x);
            long w1 = (long)(a->x - c->x) * (y - c->y) - (long)(a->y - c->y) * (x - c->x);
            long w2 = (long)(b->x - a->x) * (y - a->y) - (long)(b->y - a->y) * (x - a->x);
            if (w0 >= 0 && w1 >= 0 && w2 >= 0)
                s->px[y * s->stride + x] = col;
        }
    }
}

void gfx_gl_clear(gfx_surface *s, gfx_color col)
{
    if (s) gfx_fill(s, 0, 0, s->w, s->h, col);
    gl_clear_z = 1;
}

void gfx_gl_begin(int mode)
{
    gl_mode = mode;
    gl_nverts = 0;
}

void gfx_gl_color(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    gl_cur_col = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void gfx_gl_vertex(int x, int y, int z)
{
    if (gl_nverts < GL_MAX_VERTS) {
        gl_verts[gl_nverts].x = x;
        gl_verts[gl_nverts].y = y;
        gl_verts[gl_nverts].z = z;
        gl_verts[gl_nverts].color = gl_cur_col;
        gl_nverts++;
    }
}

void gfx_gl_end(gfx_surface *s)
{
    (void)gl_mode;
    if (!s || gl_nverts < 3) { gl_nverts = 0; return; }
    uint32_t flags = (gl_clear_z ? 1u : 0u) | 2u | 4u; /* Gouraud + depth test */
    if (gfx_gpu_driver_active() && gfx_gpu_gl_draw(s, gl_verts, gl_nverts, flags) == 0) {
        gl_clear_z = 0;
        gl_nverts = 0;
        return;
    }
    /* i686 / stopped-driver partial OpenGL fallback: flat triangles, no Z-buffer */
    for (uint32_t i = 0; i + 2 < gl_nverts; i += 3)
        sw_flat_tri(s, &gl_verts[i], &gl_verts[i + 1], &gl_verts[i + 2]);
    gl_clear_z = 0;
    gl_nverts = 0;
}

const char *gfx_gl_info(void)
{
    struct kiwi_gpu_info info;
    memset(&info, 0, sizeof info);
    if (gfx_gpu_driver_active() && gfx_gpu_info(&info) == 0 && !strcmp(info.name, "GPUdX64"))
        return "KiwiGL-x64 (Z-Buffer + Gouraud, GPUdX64)";
    return "KiwiGL-i686-fallback (flat subset, no Z-Buffer)";
}
