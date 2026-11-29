/* GPUdX64: 64-bit accelerated /dev/gpu0 backend with PCI VirtIO-GPU / QEMU BGA probe. */
#include <stdint.h>

extern int x64_fb_set_mode(uint32_t w, uint32_t h, uint32_t bpp);

static inline void outl(uint16_t p, uint32_t v)
{
    __asm__ volatile ("outl %0,%1" :: "a"(v), "Nd"(p));
}
static inline uint32_t inl(uint16_t p)
{
    uint32_t v;
    __asm__ volatile ("inl %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static inline void outw(uint16_t p, uint16_t v)
{
    __asm__ volatile ("outw %0,%1" :: "a"(v), "Nd"(p));
}
static inline uint16_t inw(uint16_t p)
{
    uint16_t v;
    __asm__ volatile ("inw %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}

static uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off)
{
    uint32_t addr = 0x80000000u | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) |
                    ((uint32_t)fn << 8) | (off & 0xfcu);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

struct gpu_info_abi {
    uint32_t version, vendor_id, device_id, hardware_accel, backend;
    uint32_t vram, max_texture, dwm, flags;
    char name[32], backend_name[32];
};
struct gpu_stats_abi {
    uint32_t blur_requests, blur_pixels, fills, flushes, failures;
};
struct gpu32_blur {
    uint32_t px, stride;
    int32_t x, y, w, h, radius;
};
struct gpu32_fill {
    uint32_t px, stride;
    int32_t x, y, w, h;
    uint32_t color, alpha;
};
struct gpu32_round_blend {
    uint32_t px, stride;
    int32_t x, y, w, h;
    uint32_t color, alpha;
    int32_t radius;
};
struct gpu32_round_frame {
    uint32_t px, stride;
    int32_t x, y, w, h;
    uint32_t color;
    int32_t radius;
};
struct gpu32_round_blur {
    uint32_t px, stride;
    int32_t x, y, w, h;
    int32_t radius, corner_radius;
};
struct gpu32_backdrop {
    uint32_t px, width, height, stride, top, bottom;
};
struct gpu32_gl_vert {
    int32_t x, y, z;
    uint32_t color;
};
struct gpu32_gl {
    uint32_t px, stride, width, height, nverts, flags, verts;
};
struct gpu32_fb_mode { uint32_t width, height, bpp; };

static struct gpu_stats_abi g_stats;
static int g_probed;
static uint32_t g_vendor, g_device, g_hw;
static int32_t g_driver_pid = 1; /* GPUdX64 active by default */
static int32_t g_sod64_active = 1; /* SOD64 Protected Mode active by default */
static uint32_t blur_tmp[2048 * 256]; /* up to 2048x256 fast kernel scratch */
static int32_t gl_zbuf[1024 * 768];   /* hardware-accel x64 Z-buffer */

static void copy_str(char *dst, const char *src, int n)
{
    int i = 0;
    while (src[i] && i + 1 < n) { dst[i] = src[i]; i++; }
    while (i < n) dst[i++] = 0;
}

static void gpu64_probe(void)
{
    if (g_probed) return;
    g_probed = 1;
    uint32_t bga_v = 0, bga_d = 0;
    for (uint8_t dev = 0; dev < 32; dev++) {
        uint32_t id = pci_read32(0, dev, 0, 0);
        if (id == 0xffffffffu) continue;
        uint16_t vid = (uint16_t)id, did = (uint16_t)(id >> 16);
        if (vid == 0x1AF4u && did == 0x1050u) {
            g_vendor = vid; g_device = did; g_hw = 1;
            return;
        }
        if (vid == 0x1234u && did == 0x1111u) {
            bga_v = vid; bga_d = did;
        }
        /* Intel and AMD display controllers use the generic Multiboot/GOP
         * framebuffer path until a vendor command-stream driver is added. */
        uint32_t classcode = pci_read32(0, dev, 0, 8) >> 16;
        if ((vid == 0x8086u || vid == 0x1002u) && (classcode >> 8) == 0x03u &&
            !g_vendor) {
            g_vendor = vid; g_device = did; g_hw = 0;
        }
    }
    if (bga_v) {
        g_vendor = bga_v; g_device = bga_d; g_hw = 1;
        return;
    }
    outw(0x1CE, 0);
    uint16_t vbe = inw(0x1CF);
    if (vbe >= 0xB0C0u && vbe <= 0xB0CFu) {
        g_vendor = 0x1234u; g_device = 0x1111u; g_hw = 1;
    }
}

/* 64-bit SWAR alpha blend of one pixel */
static inline uint32_t blend_px(uint32_t dst, uint32_t src, uint32_t a)
{
    if (a >= 255) return src & 0xffffffu;
    if (a == 0) return dst & 0xffffffu;
    uint64_t s = ((uint64_t)(src & 0xff00ffu)) | ((uint64_t)(src & 0x00ff00u) << 24);
    uint64_t d = ((uint64_t)(dst & 0xff00ffu)) | ((uint64_t)(dst & 0x00ff00u) << 24);
    uint64_t ia = 255u - a;
    uint64_t r = (s * a + d * ia + 0x008000800080ull) >> 8;
    return (uint32_t)((r & 0xff00ffu) | ((r >> 24) & 0x00ff00u));
}

static int valid_rect(uint32_t px_va, uint32_t stride, int32_t w, int32_t h)
{
    if (!px_va || stride == 0 || w <= 0 || h <= 0) return 0;
    if (w > 2048 || h > 2048 || stride > 4096) return 0;
    return 1;
}

/* Separable O(1)-per-pixel sliding-window box blur */
static int gpu64_blur_rect(uint32_t *px, uint32_t stride, int32_t x, int32_t y,
                           int32_t w, int32_t h, int32_t r, int32_t corner_r)
{
    if (r < 1) r = 1;
    if (r > 16) r = 16;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0 || w > 2048) return 0;

    int32_t bh = h > 256 ? 256 : h;
    /* Horizontal pass into blur_tmp */
    for (int32_t row = 0; row < bh; row++) {
        const uint32_t *src = px + (uint32_t)(y + row) * stride + (uint32_t)x;
        uint32_t *dst = blur_tmp + (uint32_t)row * (uint32_t)w;
        uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int32_t k = 0; k <= r && k < w; k++) {
            uint32_t c = src[k];
            sr += (c >> 16) & 0xff; sg += (c >> 8) & 0xff; sb += c & 0xff; cnt++;
        }
        for (int32_t col = 0; col < w; col++) {
            dst[col] = ((sr / cnt) << 16) | ((sg / cnt) << 8) | (sb / cnt);
            if (col + r + 1 < w) {
                uint32_t c = src[col + r + 1];
                sr += (c >> 16) & 0xff; sg += (c >> 8) & 0xff; sb += c & 0xff; cnt++;
            }
            if (col - r >= 0) {
                uint32_t c = src[col - r];
                sr -= (c >> 16) & 0xff; sg -= (c >> 8) & 0xff; sb -= c & 0xff; cnt--;
            }
        }
    }
    /* Vertical pass back to px (with optional rounded corner mask) */
    int32_t cr2 = corner_r > 0 ? corner_r * corner_r : 0;
    for (int32_t col = 0; col < w; col++) {
        uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int32_t k = 0; k <= r && k < bh; k++) {
            uint32_t c = blur_tmp[(uint32_t)k * (uint32_t)w + (uint32_t)col];
            sr += (c >> 16) & 0xff; sg += (c >> 8) & 0xff; sb += c & 0xff; cnt++;
        }
        for (int32_t row = 0; row < bh; row++) {
            int inside = 1;
            if (corner_r > 0) {
                int32_t dx = 0, dy = 0;
                if (col < corner_r) dx = corner_r - col - 1;
                else if (col >= w - corner_r) dx = col - (w - corner_r);
                if (row < corner_r) dy = corner_r - row - 1;
                else if (row >= bh - corner_r) dy = row - (bh - corner_r);
                if (dx > 0 && dy > 0 && dx * dx + dy * dy > cr2) inside = 0;
            }
            if (inside)
                px[(uint32_t)(y + row) * stride + (uint32_t)(x + col)] =
                    ((sr / cnt) << 16) | ((sg / cnt) << 8) | (sb / cnt);
            if (row + r + 1 < bh) {
                uint32_t c = blur_tmp[(uint32_t)(row + r + 1) * (uint32_t)w + (uint32_t)col];
                sr += (c >> 16) & 0xff; sg += (c >> 8) & 0xff; sb += c & 0xff; cnt++;
            }
            if (row - r >= 0) {
                uint32_t c = blur_tmp[(uint32_t)(row - r) * (uint32_t)w + (uint32_t)col];
                sr -= (c >> 16) & 0xff; sg -= (c >> 8) & 0xff; sb -= c & 0xff; cnt--;
            }
        }
    }
    g_stats.blur_requests++;
    g_stats.blur_pixels += (uint32_t)(w * bh);
    return 0;
}

int32_t x64_gpu_ioctl(uint32_t cmd, uint32_t arg_va)
{
    gpu64_probe();
    if (cmd == 0x4700) { /* GPU_GET_INFO */
        struct gpu_info_abi *in = (struct gpu_info_abi *)(uintptr_t)arg_va;
        if (!in) return -22;
        in->version = 1;
        in->vendor_id = g_vendor;
        in->device_id = g_device;
        in->hardware_accel = g_hw;
        in->backend = g_hw ? 1 : 0;
        in->vram = 16u * 1024u * 1024u;
        in->max_texture = 4096u;
        in->dwm = 1;
        in->flags = 1;
        copy_str(in->name, "GPUdX64", 32);
        copy_str(in->backend_name,
                 g_vendor == 0x1AF4u ? "virtio-gpu-x64" :
                 g_vendor == 0x8086u ? "intel-framebuffer-basic" :
                 g_vendor == 0x1002u ? "amd-framebuffer-basic" :
                 g_hw ? "qemu-bga-x64" : "software-x64", 32);
        return 0;
    }
    if (cmd == 0x4701) { /* GPU_GET_STATS */
        struct gpu_stats_abi *st = (struct gpu_stats_abi *)(uintptr_t)arg_va;
        if (!st) return -22;
        *st = g_stats;
        return 0;
    }
    if (cmd == 0x4702) { /* GPU_BLUR */
        const struct gpu32_blur *b = (const struct gpu32_blur *)(uintptr_t)arg_va;
        if (!b || !valid_rect(b->px, b->stride, b->w, b->h)) { g_stats.failures++; return -22; }
        return gpu64_blur_rect((uint32_t *)(uintptr_t)b->px, b->stride, b->x, b->y, b->w, b->h, b->radius, 0);
    }
    if (cmd == 0x4703) { /* GPU_FILL */
        const struct gpu32_fill *f = (const struct gpu32_fill *)(uintptr_t)arg_va;
        if (!f || !valid_rect(f->px, f->stride, f->w, f->h)) { g_stats.failures++; return -22; }
        uint32_t *px = (uint32_t *)(uintptr_t)f->px;
        int32_t x0 = f->x < 0 ? 0 : f->x, y0 = f->y < 0 ? 0 : f->y;
        for (int32_t r = 0; r < f->h; r++) {
            uint32_t *row = px + (uint32_t)(y0 + r) * f->stride + (uint32_t)x0;
            for (int32_t c = 0; c < f->w; c++)
                row[c] = blend_px(row[c], f->color, f->alpha);
        }
        g_stats.fills++;
        return 0;
    }
    if (cmd == 0x4704) { g_stats.flushes++; return 0; } /* GPU_FLUSH */
    if (cmd == 0x4705) { /* GPU_SET_MODE */
        const struct gpu32_fb_mode *m = (const struct gpu32_fb_mode *)(uintptr_t)arg_va;
        if (!m) return -22;
        return x64_fb_set_mode(m->width, m->height, m->bpp);
    }
    if (cmd == 0x4706) { /* GPU_ROUND_BLEND */
        const struct gpu32_round_blend *rb = (const struct gpu32_round_blend *)(uintptr_t)arg_va;
        if (!rb || !valid_rect(rb->px, rb->stride, rb->w, rb->h)) { g_stats.failures++; return -22; }
        uint32_t *px = (uint32_t *)(uintptr_t)rb->px;
        int32_t rad = rb->radius < 0 ? 0 : rb->radius;
        int32_t r2 = rad * rad;
        for (int32_t row = 0; row < rb->h; row++) {
            if (rb->y + row < 0) continue;
            uint32_t *dst = px + (uint32_t)(rb->y + row) * rb->stride;
            for (int32_t col = 0; col < rb->w; col++) {
                if (rb->x + col < 0) continue;
                int32_t dx = 0, dy = 0;
                if (col < rad) dx = rad - col - 1;
                else if (col >= rb->w - rad) dx = col - (rb->w - rad);
                if (row < rad) dy = rad - row - 1;
                else if (row >= rb->h - rad) dy = row - (rb->h - rad);
                if (dx > 0 && dy > 0 && dx * dx + dy * dy > r2) continue;
                dst[rb->x + col] = blend_px(dst[rb->x + col], rb->color, rb->alpha);
            }
        }
        g_stats.fills++;
        return 0;
    }
    if (cmd == 0x4707) { /* GPU_ROUND_FRAME */
        const struct gpu32_round_frame *rf = (const struct gpu32_round_frame *)(uintptr_t)arg_va;
        if (!rf || !valid_rect(rf->px, rf->stride, rf->w, rf->h)) { g_stats.failures++; return -22; }
        uint32_t *px = (uint32_t *)(uintptr_t)rf->px;
        int32_t rad = rf->radius < 0 ? 0 : rf->radius;
        int32_t r_out = rad * rad;
        int32_t r_in = rad > 1 ? (rad - 1) * (rad - 1) : 0;
        for (int32_t row = 0; row < rf->h; row++) {
            if (rf->y + row < 0) continue;
            uint32_t *dst = px + (uint32_t)(rf->y + row) * rf->stride;
            for (int32_t col = 0; col < rf->w; col++) {
                if (rf->x + col < 0) continue;
                int32_t dx = 0, dy = 0;
                if (col < rad) dx = rad - col - 1;
                else if (col >= rf->w - rad) dx = col - (rf->w - rad);
                if (row < rad) dy = rad - row - 1;
                else if (row >= rf->h - rad) dy = row - (rf->h - rad);
                if (dx > 0 && dy > 0) {
                    int32_t d2 = dx * dx + dy * dy;
                    if (d2 <= r_out && d2 >= r_in) dst[rf->x + col] = rf->color;
                } else if (row == 0 || row == rf->h - 1 || col == 0 || col == rf->w - 1) {
                    dst[rf->x + col] = rf->color;
                }
            }
        }
        return 0;
    }
    if (cmd == 0x4708) { /* GPU_ROUND_BLUR */
        const struct gpu32_round_blur *rb = (const struct gpu32_round_blur *)(uintptr_t)arg_va;
        if (!rb || !valid_rect(rb->px, rb->stride, rb->w, rb->h)) { g_stats.failures++; return -22; }
        return gpu64_blur_rect((uint32_t *)(uintptr_t)rb->px, rb->stride, rb->x, rb->y, rb->w, rb->h,
                               rb->radius, rb->corner_radius);
    }
    if (cmd == 0x4709) { g_driver_pid = 1; return 0; } /* GPU_REGISTER_DRIVER */
    if (cmd == 0x470A) { return g_driver_pid; }        /* GPU_DRIVER_PID */
    if (cmd == 0x470C) { /* GPU_CONTROL: 0=stop,1=start,2=crash gpudx64; 10=stop,11=start,12=query sod64 */
        if (arg_va == 10) { g_sod64_active = 0; return 0; }
        if (arg_va == 11) { g_sod64_active = 1; return 0; }
        if (arg_va == 12) return g_sod64_active;
        g_driver_pid = (arg_va == 1) ? 1 : 0;
        return 0;
    }
    if (cmd == 0x470D) { /* GPU_GL_DRAW: Z-buffered Gouraud triangle rasterizer */
        const struct gpu32_gl *gl = (const struct gpu32_gl *)(uintptr_t)arg_va;
        if (!gl || !gl->px || !gl->verts || !gl->width || !gl->height || gl->width > 1024 || gl->height > 768)
            return -22;
        uint32_t *px = (uint32_t *)(uintptr_t)gl->px;
        const struct gpu32_gl_vert *v = (const struct gpu32_gl_vert *)(uintptr_t)gl->verts;
        if (gl->flags & 1u) {
            uint32_t zn = gl->width * gl->height;
            for (uint32_t i = 0; i < zn; i++) gl_zbuf[i] = 0x7fffffff;
        }
        for (uint32_t t = 0; t + 2 < gl->nverts; t += 3) {
            const struct gpu32_gl_vert *a = &v[t], *b = &v[t + 1], *c = &v[t + 2];
            int64_t area = (int64_t)(b->x - a->x) * (c->y - a->y) - (int64_t)(b->y - a->y) * (c->x - a->x);
            if (area == 0) continue;
            if (area < 0) { const struct gpu32_gl_vert *tmp = b; b = c; c = tmp; area = -area; }
            int32_t minx = a->x < b->x ? (a->x < c->x ? a->x : c->x) : (b->x < c->x ? b->x : c->x);
            int32_t maxx = a->x > b->x ? (a->x > c->x ? a->x : c->x) : (b->x > c->x ? b->x : c->x);
            int32_t miny = a->y < b->y ? (a->y < c->y ? a->y : c->y) : (b->y < c->y ? b->y : c->y);
            int32_t maxy = a->y > b->y ? (a->y > c->y ? a->y : c->y) : (b->y > c->y ? b->y : c->y);
            if (minx < 0) minx = 0; if (miny < 0) miny = 0;
            if (maxx >= (int32_t)gl->width) maxx = (int32_t)gl->width - 1;
            if (maxy >= (int32_t)gl->height) maxy = (int32_t)gl->height - 1;
            uint32_t ar = (a->color >> 16) & 0xff, ag = (a->color >> 8) & 0xff, ab = a->color & 0xff;
            uint32_t br = (b->color >> 16) & 0xff, bg = (b->color >> 8) & 0xff, bb = b->color & 0xff;
            uint32_t cr = (c->color >> 16) & 0xff, cg = (c->color >> 8) & 0xff, cb = c->color & 0xff;
            for (int32_t py = miny; py <= maxy; py++) {
                for (int32_t px_x = minx; px_x <= maxx; px_x++) {
                    int64_t w0 = (int64_t)(c->x - b->x) * (py - b->y) - (int64_t)(c->y - b->y) * (px_x - b->x);
                    int64_t w1 = (int64_t)(a->x - c->x) * (py - c->y) - (int64_t)(a->y - c->y) * (px_x - c->x);
                    int64_t w2 = (int64_t)(b->x - a->x) * (py - a->y) - (int64_t)(b->y - a->y) * (px_x - a->x);
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    int32_t z = (int32_t)((w0 * a->z + w1 * b->z + w2 * c->z) / area);
                    uint32_t zidx = (uint32_t)py * gl->width + (uint32_t)px_x;
                    if ((gl->flags & 4u) && z >= gl_zbuf[zidx]) continue;
                    gl_zbuf[zidx] = z;
                    uint32_t col;
                    if (gl->flags & 2u) {
                        uint32_t rr = (uint32_t)((w0 * ar + w1 * br + w2 * cr) / area);
                        uint32_t gg = (uint32_t)((w0 * ag + w1 * bg + w2 * cg) / area);
                        uint32_t bb_ = (uint32_t)((w0 * ab + w1 * bb + w2 * cb) / area);
                        col = ((rr & 0xff) << 16) | ((gg & 0xff) << 8) | (bb_ & 0xff);
                    } else {
                        col = a->color & 0xffffffu;
                    }
                    px[(uint32_t)py * gl->stride + (uint32_t)px_x] = col;
                }
            }
        }
        g_stats.fills++;
        return 0;
    }
    if (cmd == 0x470B) { /* GPU_BACKDROP */
        const struct gpu32_backdrop *bd = (const struct gpu32_backdrop *)(uintptr_t)arg_va;
        if (!bd || !bd->px || !bd->width || !bd->height) return -22;
        uint32_t *px = (uint32_t *)(uintptr_t)bd->px;
        uint32_t tr = (bd->top >> 16) & 0xff, tg = (bd->top >> 8) & 0xff, tb = bd->top & 0xff;
        uint32_t br = (bd->bottom >> 16) & 0xff, bg = (bd->bottom >> 8) & 0xff, bb = bd->bottom & 0xff;
        uint32_t h = bd->height > 1 ? bd->height - 1 : 1;
        for (uint32_t y = 0; y < bd->height; y++) {
            uint32_t r = tr + ((int32_t)(br - tr) * (int32_t)y) / (int32_t)h;
            uint32_t g = tg + ((int32_t)(bg - tg) * (int32_t)y) / (int32_t)h;
            uint32_t b = tb + ((int32_t)(bb - tb) * (int32_t)y) / (int32_t)h;
            uint32_t col = (r << 16) | (g << 8) | b;
            uint32_t *row = px + y * bd->stride;
            for (uint32_t x = 0; x < bd->width; x++) row[x] = col;
        }
        return 0;
    }
    return -22;
}
