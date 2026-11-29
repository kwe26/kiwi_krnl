/* High-resolution PNG decoder (RFC 1951 inflate + PNG filters 0..4). */
#include <gfx/gfx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* ---- minimal RFC 1951 inflate ---- */
struct bit_reader {
    const uint8_t *src;
    size_t len, pos;
    uint32_t bitbuf;
    int bitcnt;
};

static uint32_t need_bits(struct bit_reader *br, int n)
{
    while (br->bitcnt < n) {
        uint8_t b = br->pos < br->len ? br->src[br->pos++] : 0;
        br->bitbuf |= (uint32_t)b << br->bitcnt;
        br->bitcnt += 8;
    }
    uint32_t v = br->bitbuf & ((1u << n) - 1u);
    br->bitbuf >>= n;
    br->bitcnt -= n;
    return v;
}

static void align_bits(struct bit_reader *br)
{
    int drop = br->bitcnt & 7;
    br->bitbuf >>= drop;
    br->bitcnt -= drop;
}

#define MAX_BITS 15
#define MAX_SYMS 288
struct huff_tbl {
    uint16_t count[MAX_BITS + 1];
    uint16_t sym[MAX_SYMS];
};

static int huff_build(struct huff_tbl *h, const uint8_t *lens, int n)
{
    uint16_t offs[MAX_BITS + 1];
    memset(h->count, 0, sizeof(h->count));
    for (int i = 0; i < n; i++) {
        if (lens[i] > MAX_BITS) return -1;
        h->count[lens[i]]++;
    }
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int b = 1; b <= MAX_BITS; b++) {
        left <<= 1;
        left -= h->count[b];
        if (left < 0) return -1;
    }
    offs[1] = 0;
    for (int b = 1; b < MAX_BITS; b++)
        offs[b + 1] = offs[b] + h->count[b];
    for (int i = 0; i < n; i++)
        if (lens[i]) h->sym[offs[lens[i]]++] = (uint16_t)i;
    return 0;
}

static int huff_decode(struct bit_reader *br, const struct huff_tbl *h)
{
    int code = 0, first = 0, index = 0;
    for (int b = 1; b <= MAX_BITS; b++) {
        code |= (int)need_bits(br, 1);
        int cnt = h->count[b];
        if (code - cnt < first)
            return h->sym[index + (code - first)];
        index += cnt;
        first += cnt;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static int inflate_zlib(const uint8_t *src, size_t slen, uint8_t *dst, size_t dlen)
{
    if (slen < 6) return -1;
    if ((src[0] & 0x0f) != 8) return -1;
    size_t hdr = (src[1] & 0x20) ? 6 : 2;
    if (hdr > slen) return -1;

    struct bit_reader br = { src + hdr, slen - hdr, 0, 0, 0 };
    size_t out = 0;
    int bfinal = 0;

    static const uint16_t lbase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const uint8_t lextra[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const uint16_t dbase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const uint8_t dextra[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    static const uint8_t cl_order[19] = {
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    };

    while (!bfinal) {
        bfinal = (int)need_bits(&br, 1);
        int btype = (int)need_bits(&br, 2);
        if (btype == 0) {
            align_bits(&br);
            uint16_t len = (uint16_t)need_bits(&br, 16);
            uint16_t nlen = (uint16_t)need_bits(&br, 16);
            if ((uint16_t)(len ^ 0xffffu) != nlen) return -1;
            for (uint16_t i = 0; i < len; i++) {
                uint8_t b = (uint8_t)need_bits(&br, 8);
                if (out < dlen) dst[out++] = b;
            }
            continue;
        }
        if (btype != 1 && btype != 2) return -1;
        struct huff_tbl lit_tbl, dist_tbl;
        uint8_t llens[288], dlens[32];
        if (btype == 1) {
            for (int i = 0; i <= 143; i++) llens[i] = 8;
            for (int i = 144; i <= 255; i++) llens[i] = 9;
            for (int i = 256; i <= 279; i++) llens[i] = 7;
            for (int i = 280; i <= 287; i++) llens[i] = 8;
            for (int i = 0; i < 32; i++) dlens[i] = 5;
            huff_build(&lit_tbl, llens, 288);
            huff_build(&dist_tbl, dlens, 32);
        } else {
            int hlit = (int)need_bits(&br, 5) + 257;
            int hdist = (int)need_bits(&br, 5) + 1;
            int hclen = (int)need_bits(&br, 4) + 4;
            uint8_t clens[19];
            memset(clens, 0, sizeof(clens));
            for (int i = 0; i < hclen; i++)
                clens[cl_order[i]] = (uint8_t)need_bits(&br, 3);
            struct huff_tbl cl_tbl;
            if (huff_build(&cl_tbl, clens, 19) < 0) return -1;
            uint8_t all[288 + 32];
            int total = hlit + hdist;
            int idx = 0;
            while (idx < total) {
                int s = huff_decode(&br, &cl_tbl);
                if (s < 0) return -1;
                if (s < 16) {
                    all[idx++] = (uint8_t)s;
                } else {
                    int rep = 0;
                    uint8_t val = 0;
                    if (s == 16) {
                        if (idx == 0) return -1;
                        val = all[idx - 1];
                        rep = 3 + (int)need_bits(&br, 2);
                    } else if (s == 17) {
                        rep = 3 + (int)need_bits(&br, 3);
                    } else {
                        rep = 11 + (int)need_bits(&br, 7);
                    }
                    while (rep-- > 0 && idx < total) all[idx++] = val;
                }
            }
            if (huff_build(&lit_tbl, all, hlit) < 0) return -1;
            if (huff_build(&dist_tbl, all + hlit, hdist) < 0) return -1;
        }
        for (;;) {
            int s = huff_decode(&br, &lit_tbl);
            if (s < 0) return -1;
            if (s < 256) {
                if (out < dlen) dst[out++] = (uint8_t)s;
            } else if (s == 256) {
                break;
            } else {
                int li = s - 257;
                if (li < 0 || li >= 29) return -1;
                uint32_t len = lbase[li] + need_bits(&br, lextra[li]);
                int di = huff_decode(&br, &dist_tbl);
                if (di < 0 || di >= 30) return -1;
                uint32_t dist = dbase[di] + need_bits(&br, dextra[di]);
                if (dist == 0 || dist > out) return -1;
                for (uint32_t i = 0; i < len; i++) {
                    uint8_t b = dst[out - dist];
                    if (out < dlen) dst[out++] = b;
                }
            }
        }
    }
    return (int)out;
}

static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c)
{
    int p = (int)a + (int)b - (int)c;
    int pa = p - (int)a; if (pa < 0) pa = -pa;
    int pb = p - (int)b; if (pb < 0) pb = -pb;
    int pc = p - (int)c; if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

gfx_surface *gfx_load_png(const char *path)
{
    if (!path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) < 0) { fclose(f); return 0; }
    long flen = ftell(f);
    rewind(f);
    if (flen < 33 || flen > 8 * 1024 * 1024) { fclose(f); return 0; }
    uint8_t *buf = malloc((size_t)flen);
    if (!buf || fread(buf, 1, (size_t)flen, f) != (size_t)flen) {
        fclose(f); free(buf); return 0;
    }
    fclose(f);

    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if (memcmp(buf, sig, 8) != 0) { free(buf); return 0; }

    uint32_t w = 0, h = 0;
    uint8_t depth = 0, ctype = 0, interlace = 0;
    uint8_t plte[256][3];
    int nplte = 0;
    uint8_t *idat = 0;
    size_t idat_len = 0, idat_cap = 0;

    size_t off = 8;
    while (off + 12 <= (size_t)flen) {
        uint32_t clen = be32(buf + off);
        const uint8_t *tag = buf + off + 4;
        const uint8_t *data = buf + off + 8;
        if (off + 12 + clen > (size_t)flen) break;
        if (!memcmp(tag, "IHDR", 4) && clen >= 13) {
            w = be32(data); h = be32(data + 4);
            depth = data[8]; ctype = data[9]; interlace = data[12];
        } else if (!memcmp(tag, "PLTE", 4)) {
            nplte = (int)(clen / 3);
            if (nplte > 256) nplte = 256;
            for (int i = 0; i < nplte; i++) {
                plte[i][0] = data[i * 3];
                plte[i][1] = data[i * 3 + 1];
                plte[i][2] = data[i * 3 + 2];
            }
        } else if (!memcmp(tag, "IDAT", 4)) {
            if (idat_len + clen > idat_cap) {
                size_t ncap = idat_cap ? idat_cap * 2 : 65536;
                while (ncap < idat_len + clen) ncap *= 2;
                uint8_t *ni = realloc(idat, ncap);
                if (!ni) { free(idat); free(buf); return 0; }
                idat = ni; idat_cap = ncap;
            }
            memcpy(idat + idat_len, data, clen);
            idat_len += clen;
        } else if (!memcmp(tag, "IEND", 4)) {
            break;
        }
        off += 12 + clen;
    }
    free(buf);

    if (!w || !h || w > 4096 || h > 4096 || depth != 8 || interlace != 0 || !idat) {
        free(idat); return 0;
    }
    int bpp = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : ctype == 6 ? 4 : 0;
    if (!bpp) { free(idat); return 0; }

    size_t stride = (size_t)w * (size_t)bpp;
    size_t raw_len = (stride + 1) * (size_t)h;
    uint8_t *raw = malloc(raw_len);
    if (!raw) { free(idat); return 0; }
    int dec = inflate_zlib(idat, idat_len, raw, raw_len);
    free(idat);
    if (dec < (int)raw_len) { free(raw); return 0; }

    gfx_surface *s = gfx_surface_new((int)w, (int)h);
    if (!s) { free(raw); return 0; }

    for (uint32_t y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (stride + 1) + 1;
        uint8_t *prev = y ? (raw + (size_t)(y - 1) * (stride + 1) + 1) : 0;
        uint8_t ftype = raw[(size_t)y * (stride + 1)];
        for (size_t i = 0; i < stride; i++) {
            uint8_t a = i >= (size_t)bpp ? row[i - bpp] : 0;
            uint8_t b = prev ? prev[i] : 0;
            uint8_t c = (prev && i >= (size_t)bpp) ? prev[i - bpp] : 0;
            if (ftype == 1) row[i] = (uint8_t)(row[i] + a);
            else if (ftype == 2) row[i] = (uint8_t)(row[i] + b);
            else if (ftype == 3) row[i] = (uint8_t)(row[i] + ((a + b) >> 1));
            else if (ftype == 4) row[i] = (uint8_t)(row[i] + paeth(a, b, c));
        }
        uint32_t *dst = s->px + y * (uint32_t)s->stride;
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *px = row + x * (uint32_t)bpp;
            uint8_t r = 0, g = 0, b = 0;
            if (ctype == 0 || ctype == 4) { r = g = b = px[0]; }
            else if (ctype == 2 || ctype == 6) { r = px[0]; g = px[1]; b = px[2]; }
            else if (ctype == 3 && px[0] < nplte) { r = plte[px[0]][0]; g = plte[px[0]][1]; b = plte[px[0]][2]; }
            dst[x] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
    }
    free(raw);
    return s;
}

int gfx_draw_png(gfx_surface *s, const char *path, int x, int y, int w, int h)
{
    if (!s || !path) return -1;
    gfx_surface *img = gfx_load_png(path);
    if (!img) return -1;
    if (w <= 0) w = img->w;
    if (h <= 0) h = img->h;
    for (int dy = 0; dy < h; dy++) {
        int py = y + dy;
        if (py < s->clip.y || py >= s->clip.y + s->clip.h) continue;
        uint32_t sy_fp = (uint32_t)(((uint64_t)dy * (uint64_t)(img->h - 1) << 8) / (uint32_t)(h > 1 ? h - 1 : 1));
        int sy0 = (int)(sy_fp >> 8), sy1 = sy0 + 1 < img->h ? sy0 + 1 : sy0;
        uint32_t fy = sy_fp & 0xffu, ify = 256u - fy;
        for (int dx = 0; dx < w; dx++) {
            int px = x + dx;
            if (px < s->clip.x || px >= s->clip.x + s->clip.w) continue;
            uint32_t sx_fp = (uint32_t)(((uint64_t)dx * (uint64_t)(img->w - 1) << 8) / (uint32_t)(w > 1 ? w - 1 : 1));
            int sx0 = (int)(sx_fp >> 8), sx1 = sx0 + 1 < img->w ? sx0 + 1 : sx0;
            uint32_t fx = sx_fp & 0xffu, ifx = 256u - fx;
            uint32_t c00 = img->px[sy0 * img->stride + sx0];
            uint32_t c10 = img->px[sy0 * img->stride + sx1];
            uint32_t c01 = img->px[sy1 * img->stride + sx0];
            uint32_t c11 = img->px[sy1 * img->stride + sx1];
            uint32_t w00 = ifx * ify, w10 = fx * ify, w01 = ifx * fy, w11 = fx * fy;
            uint32_t r = (((c00 >> 16) & 0xff) * w00 + ((c10 >> 16) & 0xff) * w10 + ((c01 >> 16) & 0xff) * w01 + ((c11 >> 16) & 0xff) * w11) >> 16;
            uint32_t g = (((c00 >> 8) & 0xff) * w00 + ((c10 >> 8) & 0xff) * w10 + ((c01 >> 8) & 0xff) * w01 + ((c11 >> 8) & 0xff) * w11) >> 16;
            uint32_t b = ((c00 & 0xff) * w00 + (c10 & 0xff) * w10 + (c01 & 0xff) * w01 + (c11 & 0xff) * w11) >> 16;
            s->px[py * s->stride + px] = (r << 16) | (g << 8) | b;
        }
    }
    gfx_surface_free(img);
    return 0;
}
