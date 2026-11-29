/*
 * x86_64 graphical checkpoint.  It uses QEMU/Bochs BGA directly while the
 * user-mode compatibility layer needed by KJS is being migrated.
 */
#include <stdint.h>
#include <kiwi/abi64.h>

#define VBE_INDEX  0x1ce
#define VBE_DATA   0x1cf
#define VBE_ID     0
#define VBE_XRES   1
#define VBE_YRES   2
#define VBE_BPP    3
#define VBE_ENABLE 4
#define VBE_VIRT_W 6
#define VBE_XOFF   8
#define VBE_YOFF   9
#define VBE_ENABLED 1
#define VBE_LFB     0x40
#define FB_PHYS      0xfd000000ull

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0,%1" :: "a"(value), "Nd"(port));
}
static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1,%0" : "=a"(value) : "Nd"(port));
    return value;
}
static inline void outw(uint16_t port, uint16_t value)
{
    __asm__ volatile ("outw %0,%1" :: "a"(value), "Nd"(port));
}
static inline void vbe_write(uint16_t index, uint16_t value)
{
    outw(VBE_INDEX, index);
    outw(VBE_DATA, value);
}
static void serial_write(const char *s)
{
    while (*s) {
        while (!(inb(0x3fd) & 0x20)) {}
        outb(0x3f8, (uint8_t)*s++);
    }
}
static void fill(uint32_t *fb, int x, int y, int w, int h, uint32_t color)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            fb[(y + j) * 800 + x + i] = color;
}
static void bga_screen(void)
{
    vbe_write(VBE_ENABLE, 0);
    vbe_write(VBE_XRES, 800);
    vbe_write(VBE_YRES, 600);
    vbe_write(VBE_BPP, 32);
    vbe_write(VBE_VIRT_W, 800);
    vbe_write(VBE_XOFF, 0);
    vbe_write(VBE_YOFF, 0);
    vbe_write(VBE_ENABLE, VBE_ENABLED | VBE_LFB);

    uint32_t *fb = (uint32_t *)(uintptr_t)FB_PHYS;
    for (int y = 0; y < 600; y++) {
        uint32_t r = 8 + (uint32_t)y * 24 / 600;
        uint32_t g = 18 + (uint32_t)y * 60 / 600;
        uint32_t b = 45 + (uint32_t)y * 85 / 600;
        uint32_t color = (r << 16) | (g << 8) | b; /* XRGB8888 */
        for (int x = 0; x < 800; x++) fb[y * 800 + x] = color;
    }
    /* Four-pane Kiwi mark, rendered at native 32-bit colour depth. */
    fill(fb, 328, 236, 64, 64, 0x5bc6ff);
    fill(fb, 408, 236, 64, 64, 0x91e2ff);
    fill(fb, 328, 316, 64, 64, 0x91e2ff);
    fill(fb, 408, 316, 64, 64, 0x5bc6ff);
    fill(fb, 272, 424, 256, 4, 0x5bc6ff);
    fill(fb, 272, 424, 108, 4, 0xb6edff);
}
extern void x64_cpu_init(uint64_t kernel_rsp0);
extern int x64_compat_elf_start(uint32_t mbi_addr);
static uint8_t x64_kernel_stack[16384] __attribute__((aligned(16)));

void kmain64(uint32_t multiboot_info)
{
    (void)multiboot_info;
    x64_cpu_init((uint64_t)(uintptr_t)x64_kernel_stack + sizeof x64_kernel_stack);
    bga_screen();
    serial_write("\nKiwi x86_64 kernel: long mode and XRGB8888 display active\n");
    serial_write("Loading i386 ELF compatibility module: ");
    if (!x64_compat_elf_start(multiboot_info))
        serial_write("no valid module\n");
    for (;;) __asm__ volatile ("hlt");
}
