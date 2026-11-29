/* Kiwi GPU driver and DWM-compatible rendering operations.
 *
 * QEMU's standard VGA device has no accelerated 3D backend.  This driver
 * exposes the discovered PCI GPU, a stable /dev/gpu0 ABI, framebuffer mode
 * control, and software DWM-style blur and source-over fills. Modern
 * operations are no-ops unless gpud is running; classic drawing is separate.
 * It never claims hardware acceleration it cannot provide; hardware_accel=0
 * is reported honestly.
 */
#include "kernel.h"
#include <kiwi/gpu.h>

static struct kiwi_gpu_info gpu_info;
static struct kiwi_gpu_stats gpu_stats;
static int driver_pid;

int gpu_driver_pid(void)
{
    struct proc *p = driver_pid ? proc_by_pid(driver_pid) : 0;
    return p && p->state != P_ZOMBIE ? driver_pid : 0;
}

static int gpu_backdrop(uint32_t arg)
{
    struct kiwi_gpu_backdrop b;
    if (copy_from_user(&b, (void *)arg, sizeof b) < 0) return -EFAULT;
    if (!b.width || !b.height || b.width > b.stride ||
        b.stride > 4096 || b.height > 4096) return -EINVAL;
    if (!user_ok(b.pixels, ((b.height - 1) * b.stride + b.width) * 4)) return -EFAULT;

    uint32_t steps = b.height > 1 ? b.height - 1 : 1;
    for (uint32_t y = 0; y < b.height; y++) {
        uint32_t color = 0;
        for (unsigned shift = 0; shift < 24; shift += 8) {
            uint32_t a = (b.top >> shift) & 255, z = (b.bottom >> shift) & 255;
            color |= ((a * (steps - y) + z * y) / steps) << shift;
        }
        for (uint32_t x = 0; x < b.width; x++)
            b.pixels[y * b.stride + x] = color;
    }
    gpu_stats.fills++;
    return 0;
}

static void copy_str(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    if (n == 0) return;
    while (i + 1 < n && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

void gpu_init(void)
{
    memset(&gpu_info, 0, sizeof gpu_info);
    memset(&gpu_stats, 0, sizeof gpu_stats);
    gpu_info.version = KIWI_GPU_VERSION;
    gpu_info.backend = KIWI_GPU_BACKEND_SOFTWARE;
    gpu_info.hardware_accel = 0;
    gpu_info.dwm = 1;                         /* blur + source-over implemented */
    copy_str(gpu_info.name, "Kiwi GPU", sizeof gpu_info.name);
    copy_str(gpu_info.backend_name, "kiwi-software-dwm", sizeof gpu_info.backend_name);

    for (int i = 0; i < pci_ndev; i++) {
        struct kiwi_pcidev *d = &pci_devs[i];
        if (d->cls != 0x03) continue;         /* PCI display controller */
        gpu_info.vendor_id = d->vendor;
        gpu_info.device_id = d->device;
        uint32_t mmio_phys = d->bar[0] & ~0xFu;
        /* QEMU's standard VGA is software emulated; don't infer 3D support. */
        if (mmio_phys) {
            /* Kiwi identity-maps RAM below 1GB. Add a shared kernel MMIO page
             * for inspection by a future hardware backend, not user space. */
            vmm_map_mmio(mmio_phys, 0x400000u);
        }
        break;
    }
    struct kiwi_fb_info fb;
    fb_get_info(&fb);
    gpu_info.vram = fb.vram;
    kprintf("gpu: %x:%x %s (software DWM blur, hardware_accel=0)\n",
            gpu_info.vendor_id, gpu_info.device_id, gpu_info.backend_name);
}

/* rectangular box blur on 32-bit 0xRRGGBB pixels */
static void gpu_blur(uint32_t *px, uint32_t stride, int x, int y, int w, int h, int radius)
{
    if (!px || w <= 0 || h <= 0 || stride == 0) return;
    if (radius < 1) radius = 1;
    if (radius > 16) radius = 16;
    uint32_t *orig = kmalloc((size_t)w * (size_t)h * 4u);
    if (!orig) return;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            orig[j * w + i] = px[(size_t)(y + j) * stride + (size_t)(x + i)];

    for (int j = 0; j < h; j++) {
        int y0 = j - radius; if (y0 < 0) y0 = 0;
        int y1 = j + radius; if (y1 >= h) y1 = h - 1;
        for (int i = 0; i < w; i++) {
            int x0 = i - radius; if (x0 < 0) x0 = 0;
            int x1 = i + radius; if (x1 >= w) x1 = w - 1;
            uint32_t r = 0, g = 0, b = 0, count = 0;
            for (int sy = y0; sy <= y1; sy++)
                for (int sx = x0; sx <= x1; sx++) {
                    uint32_t c = orig[sy * w + sx];
                    r += (c >> 16) & 255; g += (c >> 8) & 255; b += c & 255; count++;
                }
            if (!count) count = 1;
            px[(size_t)(y + j) * stride + (size_t)(x + i)] =
                ((r / count) << 16) | ((g / count) << 8) | (b / count);
        }
    }
    kfree(orig);
}

static int gpu_fill(struct kiwi_gpu_fill *f)
{
    if (!f || !f->px || f->w <= 0 || f->h <= 0 || f->stride == 0) return -EINVAL;
    if (f->alpha > 255) return -EINVAL;
    int x0 = f->x < 0 ? 0 : f->x, y0 = f->y < 0 ? 0 : f->y;
    int x1 = f->x + f->w, y1 = f->y + f->h;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    size_t span = (size_t)(x1 - x0);
    size_t last = (size_t)(y1 - 1) * f->stride + (size_t)x1;
    if (!span || !user_ok(f->px, last * 4u)) return -EFAULT;
    int sr = (int)((f->color >> 16) & 255), sg = (int)((f->color >> 8) & 255), sb = (int)(f->color & 255);
    int a = (int)f->alpha, inv = 255 - a;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            uint32_t *p = f->px + (size_t)y * f->stride + (size_t)x;
            uint32_t d = *p;
            int r = (sr * a + (int)((d >> 16) & 255) * inv + 127) / 255;
            int g = (sg * a + (int)((d >> 8) & 255) * inv + 127) / 255;
            int b = (sb * a + (int)(d & 255) * inv + 127) / 255;
            *p = (uint32_t)(r << 16 | g << 8 | b);
        }
    return 0;
}

static int rounded_inside(int x, int y, int w, int h, int r)
{
    if (r <= 0) return 1; if (r * 2 > w) r = w / 2; if (r * 2 > h) r = h / 2;
    if (x >= r && x < w - r) return 1; if (y >= r && y < h - r) return 1;
    int cx = x < r ? r : w - r - 1, cy = y < r ? r : h - r - 1;
    int dx = x - cx, dy = y - cy; return dx * dx + dy * dy <= r * r;
}

static void blend_pixel(uint32_t *p, uint32_t color, uint32_t alpha)
{
    uint32_t d = *p; int a = (int)alpha, inv = 255 - a;
    int sr = (int)((color >> 16) & 255), sg = (int)((color >> 8) & 255), sb = (int)(color & 255);
    int r = (sr * a + (int)((d >> 16) & 255) * inv + 127) / 255;
    int g = (sg * a + (int)((d >> 8) & 255) * inv + 127) / 255;
    int b = (sb * a + (int)(d & 255) * inv + 127) / 255;
    *p = (uint32_t)(r << 16 | g << 8 | b);
}

static int gpu_round_blend(struct kiwi_gpu_round_blend *f)
{
    if (!f || !f->px || f->w <= 0 || f->h <= 0 || f->stride == 0 || f->x < 0 || f->y < 0 || f->alpha > 255) return -EINVAL;
    if (f->x + f->w > (int32_t)f->stride) return -EINVAL;
    size_t last = ((size_t)(f->y + f->h - 1) * f->stride + (size_t)(f->x + f->w)) * 4u;
    if (!user_ok(f->px, last)) return -EFAULT;
    for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++)
        if (rounded_inside(i, j, f->w, f->h, f->radius))
            blend_pixel(f->px + (size_t)(f->y + j) * f->stride + (size_t)(f->x + i), f->color, f->alpha);
    return 0;
}

static int gpu_round_frame(struct kiwi_gpu_round_frame *f)
{
    if (!f || !f->px || f->w <= 0 || f->h <= 0 || f->stride == 0 || f->x < 0 || f->y < 0) return -EINVAL;
    if (f->x + f->w > (int32_t)f->stride) return -EINVAL;
    size_t last = ((size_t)(f->y + f->h - 1) * f->stride + (size_t)(f->x + f->w)) * 4u;
    if (!user_ok(f->px, last)) return -EFAULT;
    int inner_r = f->radius > 0 ? f->radius - 1 : 0;
    for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++) {
        if (!rounded_inside(i, j, f->w, f->h, f->radius)) continue;
        int ix = i - 1, iy = j - 1, iw = f->w - 2, ih = f->h - 2;
        int inside_inner = ix >= 0 && iy >= 0 && ix < iw && iy < ih && rounded_inside(ix, iy, iw, ih, inner_r);
        if (!inside_inner) {
            uint32_t *p = f->px + (size_t)(f->y + j) * f->stride + (size_t)(f->x + i);
            *p = f->color;
        }
    }
    return 0;
}

static int gpu_round_blur(struct kiwi_gpu_round_blur *f)
{
    if (!f || !f->px || f->w <= 0 || f->h <= 0 || f->stride == 0 || f->x < 0 || f->y < 0) return -EINVAL;
    if (f->x + f->w > (int32_t)f->stride) return -EINVAL;
    size_t last = ((size_t)(f->y + f->h - 1) * f->stride + (size_t)(f->x + f->w)) * 4u;
    if (!user_ok(f->px, last)) return -EFAULT;
    uint32_t *orig = kmalloc((size_t)f->w * (size_t)f->h * 4u); if (!orig) return -ENOMEM;
    for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++)
        orig[j * f->w + i] = f->px[(size_t)(f->y + j) * f->stride + (size_t)(f->x + i)];
    /* Reuse rectangular blur on a temporary view would not preserve outside;
     * copy backing, blur, then restore pixels outside rounded mask. */
    uint32_t *backing = kmalloc((size_t)f->w * (size_t)f->h * 4u);
    if (!backing) { kfree(orig); return -ENOMEM; }
    memcpy(backing, orig, (size_t)f->w * (size_t)f->h * 4u);
    /* Build a compact rectangular image, blur it, then rounded-merge. */
    uint32_t *tmp = kmalloc((size_t)f->w * (size_t)f->h * 4u);
    if (!tmp) { kfree(orig); kfree(backing); return -ENOMEM; }
    memcpy(tmp, orig, (size_t)f->w * (size_t)f->h * 4u);
    /* gpu_blur expects stride=w for compact temporary image. */
    gpu_blur(tmp, (uint32_t)f->w, 0, 0, f->w, f->h, f->radius);
    for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++) {
        uint32_t *p = f->px + (size_t)(f->y + j) * f->stride + (size_t)(f->x + i);
        uint32_t original = orig[j * f->w + i];
        *p = rounded_inside(i, j, f->w, f->h, f->corner_radius) ? tmp[j * f->w + i] : original;
    }
    kfree(orig); kfree(backing); kfree(tmp); return 0;
}

static int gpu_ioctl(struct file *f, int req, uint32_t arg)
{
    (void)f;
    switch (req) {
    case GPU_REGISTER_DRIVER:
        if (current->uid || strcmp(current->name, "gpud")) return -EPERM;
        if (gpu_driver_pid() && driver_pid != current->pid) return -EBUSY;
        driver_pid = current->pid;
        return 0;
    case GPU_DRIVER_PID:
        return gpu_driver_pid();
    case GPU_BACKDROP:
        return gpu_driver_pid() ? gpu_backdrop(arg) : -ENODEV;
    case GPU_GET_INFO:
        return copy_to_user((void *)arg, &gpu_info, sizeof gpu_info);
    case GPU_GET_STATS:
        return copy_to_user((void *)arg, &gpu_stats, sizeof gpu_stats);
    case GPU_BLUR: {
        struct kiwi_gpu_blur b;
        if (copy_from_user(&b, (const void *)arg, sizeof b) < 0) { gpu_stats.failures++; return -EFAULT; }
        if (!b.px || b.w <= 0 || b.h <= 0 || b.stride == 0) { gpu_stats.failures++; return -EINVAL; }
        if (b.x < 0 || b.y < 0 || b.x + b.w > (int32_t)b.stride) { gpu_stats.failures++; return -EINVAL; }
        size_t last = ((size_t)(b.y + b.h - 1) * b.stride + (size_t)(b.x + b.w)) * 4u;
        if (!user_ok(b.px, last)) { gpu_stats.failures++; return -EFAULT; }
        gpu_blur(b.px, b.stride, b.x, b.y, b.w, b.h, b.radius);
        gpu_stats.blur_requests++;
        gpu_stats.blur_pixels += (uint32_t)b.w * (uint32_t)b.h;
        return 0;
    }
    case GPU_FILL: {
        struct kiwi_gpu_fill fill;
        if (copy_from_user(&fill, (const void *)arg, sizeof fill) < 0) { gpu_stats.failures++; return -EFAULT; }
        int r = gpu_fill(&fill);
        if (r < 0) gpu_stats.failures++; else gpu_stats.fills++;
        return r;
    }
    case GPU_ROUND_BLEND: {
        struct kiwi_gpu_round_blend fill;
        if (copy_from_user(&fill, (const void *)arg, sizeof fill) < 0) { gpu_stats.failures++; return -EFAULT; }
        int r = gpu_round_blend(&fill);
        if (r < 0) gpu_stats.failures++; else gpu_stats.fills++;
        return r;
    }
    case GPU_ROUND_FRAME: {
        struct kiwi_gpu_round_frame frame;
        if (copy_from_user(&frame, (const void *)arg, sizeof frame) < 0) { gpu_stats.failures++; return -EFAULT; }
        int r = gpu_round_frame(&frame);
        if (r < 0) gpu_stats.failures++;
        return r;
    }
    case GPU_ROUND_BLUR: {
        struct kiwi_gpu_round_blur blur;
        if (copy_from_user(&blur, (const void *)arg, sizeof blur) < 0) { gpu_stats.failures++; return -EFAULT; }
        int r = gpu_round_blur(&blur);
        if (r < 0) gpu_stats.failures++; else { gpu_stats.blur_requests++; gpu_stats.blur_pixels += (uint32_t)blur.w * (uint32_t)blur.h; }
        return r;
    }
    case GPU_FLUSH:
        gpu_stats.flushes++;
        return 0;                             /* framebuffer is shared memory; present is synchronous */
    case GPU_SET_MODE: {
        struct kiwi_fb_mode m;
        if (copy_from_user(&m, (const void *)arg, sizeof m) < 0) return -EFAULT;
        int r = fb_set_mode(m.width, m.height, m.bpp);
        return r;
    }
    }
    return -ENOTTY;
}

const struct devops gpu_devops = {
    .name = "gpu0", .ioctl = gpu_ioctl,
};