/* x86_64 framebuffer console checkpoint. */
#include <stdint.h>
#include <kiwi/abi64.h>

#define VBE_INDEX  0x1ce
#define VBE_DATA   0x1cf
#define VBE_XRES   1
#define VBE_YRES   2
#define VBE_BPP    3
#define VBE_ENABLE 4
#define VBE_VIRT_W 6
#define VBE_XOFF   8
#define VBE_YOFF   9
#define VBE_ENABLED 1
#define VBE_LFB     0x40
#define FB_PHYS     0xfd000000ull

static uint32_t *fb;
static int console_x, console_y;

static inline void outb(uint16_t p, uint8_t v)
{
    __asm__ volatile ("outb %0,%1" :: "a"(v), "Nd"(p));
}
static inline uint8_t inb(uint16_t p)
{
    uint8_t v;
    __asm__ volatile ("inb %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static inline void outw(uint16_t p, uint16_t v)
{
    __asm__ volatile ("outw %0,%1" :: "a"(v), "Nd"(p));
}
static void vbe_write(uint16_t index, uint16_t value)
{
    outw(VBE_INDEX, index);
    outw(VBE_DATA, value);
}

/* 5x7 console glyphs, expanded to 2x2 framebuffer pixels. */
static uint64_t glyph(unsigned char c)
{
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    switch (c) {
    case 'A': return 0x1f11111f11ull; case 'B': return 0x1e111e111eull;
    case 'C': return 0x1f1010101full; case 'D': return 0x1e1111111eull;
    case 'E': return 0x1f101e101full; case 'F': return 0x1f101e1010ull;
    case 'G': return 0x1f1013171full; case 'H': return 0x11111f1111ull;
    case 'I': return 0x1f0404041full; case 'J': return 0x070202121eull;
    case 'K': return 0x1112141211ull; case 'L': return 0x101010101full;
    case 'M': return 0x111b151111ull; case 'N': return 0x1119151311ull;
    case 'O': return 0x0e1111110eull; case 'P': return 0x1e111e1010ull;
    case 'Q': return 0x0e1111150eull; case 'R': return 0x1e111e1211ull;
    case 'S': return 0x0f100e011eull; case 'T': return 0x1f04040404ull;
    case 'U': return 0x111111110eull; case 'V': return 0x1111110a04ull;
    case 'W': return 0x1111151b11ull; case 'X': return 0x110a040a11ull;
    case 'Y': return 0x110a040404ull; case 'Z': return 0x1f0204081full;
    case '0': return 0x0e1315150eull; case '1': return 0x041404041full;
    case '2': return 0x0e1102041full; case '3': return 0x1e0106111eull;
    case '4': return 0x02060a1f0202ull; case '5': return 0x1f101e011eull;
    case '6': return 0x0e101e111eull; case '7': return 0x1f01020408ull;
    case '8': return 0x0e110e110eull; case '9': return 0x0f111f010eull;
    case ':': return 0x0004000400ull; case '.': return 0x0000000004ull;
    case '-': return 0x00001f0000ull; case '_': return 0x000000001full;
    case '/': return 0x0102040810ull; case '>': return 0x1008040810ull;
    case '(': return 0x0204080802ull; case ')': return 0x0804020408ull;
    default: return 0;
    }
}
static void draw_glyph(int x, int y, unsigned char c, uint32_t color)
{
    uint64_t bits = glyph(c);
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
            if (bits & (1ull << ((6 - row) * 5 + (4 - col))))
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++)
                        fb[(y + row * 2 + dy) * 800 + x + col * 2 + dx] = color;
}
void x64_console_byte(uint8_t c)
{
    if (!fb) return;
    if (c == '\r') return;
    if (c == '\n') { console_x = 16; console_y += 18; }
    else {
        if (console_x > 770) { console_x = 16; console_y += 18; }
        draw_glyph(console_x, console_y, c, 0xd9edff);
        console_x += 12;
    }
    if (console_y > 570) console_y = 52; /* retain the title bar */
}
static void console_write(const char *s)
{
    while (*s) x64_console_byte((uint8_t)*s++);
}
static void serial_write(const char *s)
{
    while (*s) {
        while (!(inb(0x3fd) & 0x20)) {}
        outb(0x3f8, (uint8_t)*s);
        x64_console_byte((uint8_t)*s++);
    }
}
static void bga_console(void)
{
    vbe_write(VBE_ENABLE, 0);
    vbe_write(VBE_XRES, 800);
    vbe_write(VBE_YRES, 600);
    vbe_write(VBE_BPP, 32);
    vbe_write(VBE_VIRT_W, 800);
    vbe_write(VBE_XOFF, 0);
    vbe_write(VBE_YOFF, 0);
    vbe_write(VBE_ENABLE, VBE_ENABLED | VBE_LFB);
    fb = (uint32_t *)(uintptr_t)FB_PHYS;
    for (int y = 0; y < 600; y++)
        for (int x = 0; x < 800; x++)
            fb[y * 800 + x] = y < 38 ? 0x183d64 : 0x071526;
    console_x = 16;
    console_y = 12;
    console_write("KIWI X86 64  COMPATIBILITY CONSOLE");
    console_x = 16;
    console_y = 52;
}
extern void x64_cpu_init(uint64_t kernel_rsp0);
extern int x64_compat_elf_start(uint32_t mbi_addr);
static uint8_t x64_kernel_stack[16384] __attribute__((aligned(16)));

void kmain64(uint32_t multiboot_info)
{
    x64_cpu_init((uint64_t)(uintptr_t)x64_kernel_stack + sizeof x64_kernel_stack);
    bga_console();
    serial_write("\nKIWI X86 64 KERNEL: LONG MODE ACTIVE\n");
    serial_write("LOADING I386 ELF COMPATIBILITY MODULE: ");
    if (!x64_compat_elf_start(multiboot_info))
        serial_write("NO VALID MODULE\n");
    for (;;) __asm__ volatile ("hlt");
}
