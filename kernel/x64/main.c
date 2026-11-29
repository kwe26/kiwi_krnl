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
#define GLYPH(a,b,c,d,e,f,g) \
    (((uint64_t)(a) << 30) | ((uint64_t)(b) << 25) | ((uint64_t)(c) << 20) | \
     ((uint64_t)(d) << 15) | ((uint64_t)(e) << 10) | ((uint64_t)(f) << 5) | (uint64_t)(g))
static uint64_t glyph(unsigned char c)
{
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    switch (c) {
    case 'A': return GLYPH(14,17,17,31,17,17,17); case 'B': return GLYPH(30,17,17,30,17,17,30);
    case 'C': return GLYPH(15,16,16,16,16,16,15); case 'D': return GLYPH(30,17,17,17,17,17,30);
    case 'E': return GLYPH(31,16,16,30,16,16,31); case 'F': return GLYPH(31,16,16,30,16,16,16);
    case 'G': return GLYPH(15,16,16,23,17,17,15); case 'H': return GLYPH(17,17,17,31,17,17,17);
    case 'I': return GLYPH(31,4,4,4,4,4,31); case 'J': return GLYPH(7,2,2,2,18,18,12);
    case 'K': return GLYPH(17,18,20,24,20,18,17); case 'L': return GLYPH(16,16,16,16,16,16,31);
    case 'M': return GLYPH(17,27,21,17,17,17,17); case 'N': return GLYPH(17,25,21,19,17,17,17);
    case 'O': return GLYPH(14,17,17,17,17,17,14); case 'P': return GLYPH(30,17,17,30,16,16,16);
    case 'Q': return GLYPH(14,17,17,17,21,18,13); case 'R': return GLYPH(30,17,17,30,20,18,17);
    case 'S': return GLYPH(15,16,16,14,1,1,30); case 'T': return GLYPH(31,4,4,4,4,4,4);
    case 'U': return GLYPH(17,17,17,17,17,17,14); case 'V': return GLYPH(17,17,17,17,17,10,4);
    case 'W': return GLYPH(17,17,17,17,21,27,17); case 'X': return GLYPH(17,17,10,4,10,17,17);
    case 'Y': return GLYPH(17,17,10,4,4,4,4); case 'Z': return GLYPH(31,1,2,4,8,16,31);
    case '0': return GLYPH(14,17,19,21,25,17,14); case '1': return GLYPH(4,12,4,4,4,4,14);
    case '2': return GLYPH(14,17,1,2,4,8,31); case '3': return GLYPH(30,1,1,14,1,1,30);
    case '4': return GLYPH(2,6,10,18,31,2,2); case '5': return GLYPH(31,16,16,30,1,1,30);
    case '6': return GLYPH(14,16,16,30,17,17,14); case '7': return GLYPH(31,1,2,4,8,8,8);
    case '8': return GLYPH(14,17,17,14,17,17,14); case '9': return GLYPH(14,17,17,15,1,1,14);
    case ':': return GLYPH(0,4,4,0,4,4,0); case '.': return GLYPH(0,0,0,0,0,6,6);
    case '-': return GLYPH(0,0,0,31,0,0,0); case '_': return GLYPH(0,0,0,0,0,0,31);
    case '/': return GLYPH(1,2,4,8,16,0,0); case '>': return GLYPH(16,8,4,2,4,8,16);
    case '(': return GLYPH(2,4,8,8,8,4,2); case ')': return GLYPH(8,4,2,2,2,4,8);
    default: return 0;
    }
}
#undef GLYPH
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
