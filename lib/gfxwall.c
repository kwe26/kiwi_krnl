/*
 * Desktop backgrounds: solid colours, gradients, built-in patterns and
 * BMP images (see gfx_wallpaper in <gfx/gfx.h>).
 */
#include <gfx/gfx.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>

static gfx_color lerp(gfx_color a, gfx_color b, int t, int n)
{
    if (n <= 0)
        return a;
    int r = (int)(a >> 16 & 255) + ((int)(b >> 16 & 255) - (int)(a >> 16 & 255)) * t / n;
    int g = (int)(a >> 8 & 255) + ((int)(b >> 8 & 255) - (int)(a >> 8 & 255)) * t / n;
    int bl = (int)(a & 255) + ((int)(b & 255) - (int)(a & 255)) * t / n;
    return (gfx_color)(r << 16 | g << 8 | bl);
}

static int parse_color(const char *s, gfx_color *out)
{
    while (*s == ' ')
        s++;
    if (*s == '#')
        s++;
    char *end;
    unsigned long v = strtoul(s, &end, 16);
    if (end - s != 6)
        return -1;
    *out = (gfx_color)v;
    return 0;
}

static void vgradient(gfx_surface *s, gfx_color top, gfx_color bottom)
{
    for (int y = 0; y < s->h; y++)
        gfx_fill(s, 0, y, s->w, 1, lerp(top, bottom, y, s->h - 1));
}

/* ---- patterns ---- */
static void pat_grid(gfx_surface *s)
{
    vgradient(s, 0x0B1E3A, 0x16345E);
    for (int x = 0; x < s->w; x += 32)
        gfx_fill(s, x, 0, 1, s->h, 0x24507F);
    for (int y = 0; y < s->h; y += 32)
        gfx_fill(s, 0, y, s->w, 1, 0x24507F);
}

static void pat_stripes(gfx_surface *s)
{
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++)
            s->px[y * s->stride + x] = ((x + y) / 24) & 1 ? 0x2F6F4F : 0x2A6347;
}

static void pat_checker(gfx_surface *s)
{
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++)
            s->px[y * s->stride + x] = ((x / 40) ^ (y / 40)) & 1 ? 0x5A4A78 : 0x4E406A;
}

static void pat_dots(gfx_surface *s)
{
    gfx_fill(s, 0, 0, s->w, s->h, 0x20303A);
    for (int y = 12; y < s->h; y += 24)
        for (int x = 12 + (y / 24 % 2) * 12; x < s->w; x += 24)
            gfx_fill(s, x - 1, y - 1, 3, 3, 0x3E5A6B);
}

static void pat_sunset(gfx_surface *s)
{
    static const gfx_color band[] = { 0x1D1B4C, 0x4B2366, 0x8E3A6B, 0xD2645A, 0xF2A65A, 0xF7D488 };
    int n = (int)(sizeof band / sizeof band[0]) - 1;
    for (int y = 0; y < s->h; y++) {
        int pos = y * n * 256 / (s->h - 1);
        int i = pos / 256, t = pos % 256;
        gfx_fill(s, 0, y, s->w, 1, i >= n ? band[n] : lerp(band[i], band[i + 1], t, 256));
    }
}

/* a kiwi slice in the middle of a green field */
static void pat_kiwi(gfx_surface *s)
{
    vgradient(s, 0x1F5A2A, 0x123A1A);
    int cx = s->w / 2, cy = s->h / 2, r = (s->h < s->w ? s->h : s->w) / 4;
    for (int y = -r - 6; y <= r + 6; y++)
        for (int x = -r - 6; x <= r + 6; x++) {
            int d2 = x * x + y * y;
            gfx_color c;
            if (d2 > (r + 6) * (r + 6)) continue;
            else if (d2 > r * r) c = 0x6B4A2B;                 /* skin */
            else if (d2 > (r - 4) * (r - 4)) c = 0xB8D86B;     /* rim */
            else if (d2 > (r / 4) * (r / 4)) c = 0x7FBF3F;     /* flesh */
            else c = 0xF2F0C8;                                  /* core */
            gfx_pixel(s, cx + x, cy + y, c);
        }
    for (int k = 0; k < 24; k++) {                              /* seeds */
        int angle = k * 15;
        static const signed char cs[24] = { 100, 97, 87, 71, 50, 26, 0, -26, -50, -71, -87, -97,
                                            -100, -97, -87, -71, -50, -26, 0, 26, 50, 71, 87, 97 };
        int ca = cs[angle / 15 % 24], sa = cs[(angle / 15 + 18) % 24];
        int sx = cx + ca * (r / 2) / 100, sy = cy + sa * (r / 2) / 100;
        gfx_fill(s, sx - 2, sy - 3, 4, 6, 0x1A1A12);
    }
}

/* A quiet, original modern background; no external image assets needed. */
static void pat_windows11(gfx_surface *s)
{
    vgradient(s, 0x1F3A56, 0x0D1B2A);
    /* Soft circles read as Fluent-style lighting while staying software-rendered. */
    int r = s->w / 3;
    if (r > s->h / 2) r = s->h / 2;
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r)
                gfx_pixel(s, s->w * 2 / 3 + x, s->h / 3 + y, 0x28547A);
    int r2 = s->w / 5;
    for (int y = -r2; y <= r2; y++)
        for (int x = -r2; x <= r2; x++)
            if (x * x + y * y <= r2 * r2)
                gfx_pixel(s, s->w / 4 + x, s->h * 3 / 4 + y, 0x183B55);
}

static const struct { const char *name; void (*fn)(gfx_surface *); } patterns[] = {
    { "windows11", pat_windows11 }, { "grid", pat_grid }, { "stripes", pat_stripes }, { "checker", pat_checker },
    { "dots", pat_dots }, { "sunset", pat_sunset }, { "kiwi", pat_kiwi },
};

const char *const *gfx_wallpaper_patterns(void)
{
    static const char *names[sizeof patterns / sizeof patterns[0] + 1];
    for (size_t i = 0; i < sizeof patterns / sizeof patterns[0]; i++)
        names[i] = patterns[i].name;
    return names;
}

/* ---- BMP ---- */
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

gfx_surface *gfx_load_bmp(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    off_t len = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    uint8_t *b = len > 54 ? malloc((size_t)len) : 0;
    if (!b || read(fd, b, (size_t)len) != len) {
        free(b);
        close(fd);
        return 0;
    }
    close(fd);
    gfx_surface *s = 0;
    uint32_t off = le32(b + 10);
    int32_t w = (int32_t)le32(b + 18), h = (int32_t)le32(b + 22);
    int bpp = le16(b + 28), comp = (int)le32(b + 30);
    int bottom_up = h > 0;
    if (h < 0) h = -h;
    if (b[0] != 'B' || b[1] != 'M' || w <= 0 || h <= 0 || w > 4096 || h > 4096 ||
        (bpp != 24 && bpp != 32) || (comp != 0 && comp != 3))
        goto out;
    uint32_t row = (uint32_t)((w * bpp / 8 + 3) & ~3);
    if (off + row * (uint32_t)h > (uint32_t)len)
        goto out;
    if (!(s = gfx_surface_new(w, h)))
        goto out;
    for (int y = 0; y < h; y++) {
        const uint8_t *src = b + off + row * (uint32_t)(bottom_up ? h - 1 - y : y);
        for (int x = 0; x < w; x++, src += bpp / 8)
            s->px[y * s->stride + x] = (uint32_t)src[2] << 16 | (uint32_t)src[1] << 8 | src[0];
    }
out:
    free(b);
    return s;
}

/* scale an image to cover the surface, keeping its proportions */
static void cover(gfx_surface *dst, const gfx_surface *img)
{
    long sx = (long)img->w * dst->h, sy = (long)img->h * dst->w;
    int vw = sx > sy ? (int)((long)img->h * dst->w / dst->h) : img->w;   /* visible part */
    int vh = sx > sy ? img->h : (int)((long)img->w * dst->h / dst->w);
    int ox = (img->w - vw) / 2, oy = (img->h - vh) / 2;
    for (int y = 0; y < dst->h; y++) {
        int iy = oy + y * vh / dst->h;
        for (int x = 0; x < dst->w; x++)
            dst->px[y * dst->stride + x] = img->px[iy * img->stride + ox + x * vw / dst->w];
    }
}

int gfx_wallpaper(gfx_surface *s, const char *spec)
{
    gfx_color a, b;
    if (!spec || !*spec)
        spec = "pattern:windows11";
    if (!strncmp(spec, "color:", 6) && parse_color(spec + 6, &a) == 0) {
        gfx_fill(s, 0, 0, s->w, s->h, a);
        return 0;
    }
    if (!strncmp(spec, "gradient:", 9)) {
        const char *comma = strchr(spec, ',');
        if (comma && parse_color(spec + 9, &a) == 0 && parse_color(comma + 1, &b) == 0) {
            vgradient(s, a, b);
            return 0;
        }
    }
    if (!strncmp(spec, "pattern:", 8))
        for (size_t i = 0; i < sizeof patterns / sizeof patterns[0]; i++)
            if (!strcmp(spec + 8, patterns[i].name)) {
                patterns[i].fn(s);
                return 0;
            }
    if (!strncmp(spec, "image:", 6)) {
        const char *p = spec + 6;
        size_t plen = strlen(p);
        gfx_surface *img = (plen > 4 && !strcasecmp(p + plen - 4, ".png")) ? gfx_load_png(p) : gfx_load_bmp(p);
        if (img) {
            cover(s, img);
            gfx_surface_free(img);
            return 0;
        }
    }
    gfx_fill(s, 0, 0, s->w, s->h, 0x1F1F1F);
    return -1;
}
