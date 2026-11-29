/* Kiwi GPU / DWM device interface (/dev/gpu0). */
#ifndef _KIWI_GPU_H
#define _KIWI_GPU_H

#include <stdint.h>

#define KIWI_GPU_VERSION 1

#define GPU_GET_INFO  0x4700   /* struct kiwi_gpu_info * */
#define GPU_GET_STATS 0x4701   /* struct kiwi_gpu_stats * */
#define GPU_BLUR      0x4702   /* struct kiwi_gpu_blur * */
#define GPU_FILL      0x4703   /* struct kiwi_gpu_fill * */
#define GPU_FLUSH     0x4704   /* no argument; present composed frame */
#define GPU_SET_MODE  0x4705   /* struct kiwi_fb_mode * (same policy as FB_SET_MODE) */
#define GPU_ROUND_BLEND 0x4706 /* struct kiwi_gpu_round_blend * */
#define GPU_ROUND_FRAME 0x4707 /* struct kiwi_gpu_round_frame * */
#define GPU_ROUND_BLUR  0x4708 /* struct kiwi_gpu_round_blur * */

/* Deskie compositor: identify the live driver instance and render a backdrop. */
#define GPU_REGISTER_DRIVER 0x4709
#define GPU_DRIVER_PID      0x470a
#define GPU_BACKDROP        0x470b
#define GPU_CONTROL         0x470c /* 0=stop, 1=start, 2=crash */
#define GPU_GL_DRAW         0x470d /* struct kiwi_gpu_gl * */

struct kiwi_gpu_gl_vert {
    int32_t x, y, z;               /* screen x, y; fixed-point z */
    uint32_t color;                /* 0xRRGGBB */
};

struct kiwi_gpu_gl {
    uint32_t *px;
    uint32_t stride, width, height;
    uint32_t nverts, flags;        /* bit 0: clear zbuf, bit 1: gouraud, bit 2: depth test */
    struct kiwi_gpu_gl_vert *verts;
};

struct kiwi_gpu_backdrop {
    uint32_t *pixels;
    uint32_t width, height, stride;
    uint32_t top, bottom;
};

#define KIWI_GPU_BACKEND_SOFTWARE 0
#define KIWI_GPU_BACKEND_HARDWARE 1

struct kiwi_gpu_info {
    uint32_t version;
    uint32_t vendor_id, device_id;
    uint32_t hardware_accel;       /* 0: software fallback, 1: hardware backend */
    uint32_t backend;              /* KIWI_GPU_BACKEND_* */
    uint32_t vram;                 /* bytes, 0 if unknown */
    uint32_t max_texture;          /* pixels, 0 if unknown */
    uint32_t dwm;                  /* translucent blur/composition supported */
    uint32_t flags;                /* reserved */
    char     name[32];
    char     backend_name[32];
};

struct kiwi_gpu_stats {
    uint32_t blur_requests;
    uint32_t blur_pixels;
    uint32_t fills;
    uint32_t flushes;
    uint32_t failures;
};

struct kiwi_gpu_blur {
    uint32_t *px;                  /* 32-bit 0xRRGGBB pixels, modified in place */
    uint32_t stride;               /* pixels per scanline */
    int32_t  x, y, w, h;           /* rectangle to blur */
    int32_t  radius;               /* box-blur radius in pixels, 1..16 */
};

struct kiwi_gpu_round_blend {
    uint32_t *px;
    uint32_t stride;
    int32_t  x, y, w, h;
    uint32_t color;
    uint32_t alpha;                    /* 0..255 source-over alpha */
    int32_t  radius;
};

struct kiwi_gpu_round_frame {
    uint32_t *px;
    uint32_t stride;
    int32_t  x, y, w, h;
    uint32_t color;
    int32_t  radius;
};

struct kiwi_gpu_round_blur {
    uint32_t *px;
    uint32_t stride;
    int32_t  x, y, w, h;
    int32_t  radius;                   /* blur radius */
    int32_t  corner_radius;            /* rounded mask radius */
};

struct kiwi_gpu_fill {
    uint32_t *px;
    uint32_t stride;
    int32_t  x, y, w, h;
    uint32_t color;                /* 0xRRGGBB */
    uint32_t alpha;                /* 0..255 source-over alpha */
};

#endif
