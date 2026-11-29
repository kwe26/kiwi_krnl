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

#define BG_COL 0x071526u
#define FG_COL 0xd9edffu

static uint32_t *fb;
static uint32_t fb_stride = 800;
static uint32_t fb_w = 800, fb_h = 600;
static int boot_gop;
static int console_x, console_y;
static uint32_t fg_col = FG_COL;
static int ansi_state, ansi_p1, ansi_p2, ansi_has_p2;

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
static uint32_t inl(uint16_t p)
{
    uint32_t v;
    __asm__ volatile ("inl %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static void outl(uint16_t p, uint32_t v)
{
    __asm__ volatile ("outl %0,%1" :: "a"(v), "Nd"(p));
}
static uint32_t pci_read32(uint8_t dev, uint8_t off)
{
    outl(0xcf8, 0x80000000u | ((uint32_t)dev << 11) | (off & 0xfcu));
    return inl(0xcfc);
}
static void svga_write(uint16_t base, uint32_t reg, uint32_t value)
{
    outl(base, reg);
    outl((uint16_t)(base + 1), value);
}
static uint32_t svga_read(uint16_t base, uint32_t reg)
{
    outl(base, reg);
    return inl((uint16_t)(base + 1));
}
/* VMware SVGA II's linear framebuffer is sufficient for the kernel console.
 * This is intentionally not a 3D command-stream driver. */
static int vmware_svga_console(void)
{
    for (uint8_t dev = 0; dev < 32; dev++) {
        uint32_t id = pci_read32(dev, 0);
        if ((uint16_t)id != 0x15adu || (uint16_t)(id >> 16) != 0x0405u)
            continue;
        uint32_t io_bar = pci_read32(dev, 0x10);
        if (!(io_bar & 1u)) return 0;
        uint16_t io = (uint16_t)(io_bar & ~3u);
        svga_write(io, 0, 0x90000002u); /* SVGA_ID_2 */
        if (svga_read(io, 0) != 0x90000002u) return 0;
        svga_write(io, 1, 0);            /* disable while programming */
        svga_write(io, 2, 1024);
        svga_write(io, 3, 768);
        svga_write(io, 7, 32);
        svga_write(io, 1, 1);
        uint64_t addr = svga_read(io, 13); /* SVGA_REG_FB_START */
        uint32_t pitch = svga_read(io, 12); /* SVGA_REG_BYTES_PER_LINE */
        if (!addr || !pitch || addr >= (16ull << 30)) return 0;
        fb = (uint32_t *)(uintptr_t)addr;
        fb_stride = pitch / 4;
        fb_w = 1024; fb_h = 768;
        return 1;
    }
    return 0;
}
static void vga_text_clear(void)
{
    volatile uint16_t *vga = (volatile uint16_t *)(uintptr_t)0xb8000;
    for (int i = 0; i < 80 * 25; i++) vga[i] = 0x0720;
}
static void serial_init(void)
{
    outb(0x3f9, 0x00);
    outb(0x3fb, 0x80);
    outb(0x3f8, 0x01);
    outb(0x3f9, 0x00);
    outb(0x3fb, 0x03);
    outb(0x3fc, 0x03);
    outb(0x3f9, 0x01);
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
    case '/': return GLYPH(1,2,4,8,16,0,0); case '\\': return GLYPH(16,8,4,2,1,0,0);
    case '>': return GLYPH(16,8,4,2,4,8,16); case '<': return GLYPH(1,2,4,8,4,2,1);
    case '(': return GLYPH(2,4,8,8,8,4,2); case ')': return GLYPH(8,4,2,2,2,4,8);
    case '[': return GLYPH(14,8,8,8,8,8,14); case ']': return GLYPH(14,2,2,2,2,2,14);
    case '{': return GLYPH(6,8,8,16,8,8,6); case '}': return GLYPH(12,2,2,1,2,2,12);
    case '@': return GLYPH(14,17,23,21,23,16,14); case '#': return GLYPH(10,10,31,10,31,10,10);
    case '$': return GLYPH(4,15,20,14,5,30,4); case '%': return GLYPH(24,25,2,4,8,19,3);
    case '&': return GLYPH(12,18,20,8,21,18,13); case '*': return GLYPH(0,17,10,31,10,17,0);
    case '+': return GLYPH(0,4,4,31,4,4,0); case '=': return GLYPH(0,0,31,0,31,0,0);
    case '~': return GLYPH(0,0,8,21,2,0,0); case '^': return GLYPH(4,10,17,0,0,0,0);
    case '?': return GLYPH(14,17,2,4,4,0,4); case '!': return GLYPH(4,4,4,4,4,0,4);
    case ',': return GLYPH(0,0,0,0,0,4,8); case ';': return GLYPH(0,4,4,0,4,4,8);
    case '\'': return GLYPH(4,4,8,0,0,0,0); case '"': return GLYPH(10,10,0,0,0,0,0);
    case '`': return GLYPH(8,4,0,0,0,0,0); case '|': return GLYPH(4,4,4,4,4,4,4);
    default: return 0;
    }
}
#undef GLYPH
static void draw_glyph(int x, int y, unsigned char c, uint32_t color)
{
    uint32_t bg = (y < 38) ? 0x183d64u : BG_COL;
    uint64_t bits = glyph(c);
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++) {
            uint32_t px = (bits & (1ull << ((6 - row) * 5 + (4 - col)))) ? color : bg;
            for (int dy = 0; dy < 2; dy++)
                for (int dx = 0; dx < 2; dx++)
                    fb[(y + row * 2 + dy) * fb_stride + x + col * 2 + dx] = px;
        }
    for (int row = 0; row < 14; row++)
        for (int dx = 10; dx < 12; dx++)
            fb[(y + row) * fb_stride + x + dx] = bg;
}
static void draw_cursor(int on)
{
    if (!fb || console_y < 52 || console_y > 580) return;
    uint32_t col = on ? fg_col : BG_COL;
    for (int dy = 12; dy < 15; dy++)
        for (int dx = 0; dx < 10; dx++)
            fb[(console_y + dy) * fb_stride + console_x + dx] = col;
}
static void console_scroll(void)
{
    for (int y = 52; y < 582; y++)
        for (int x = 0; x < 800; x++)
            fb[y * fb_stride + x] = fb[(y + 18) * fb_stride + x];
    for (int y = 582; y < 600; y++)
        for (int x = 0; x < 800; x++)
            fb[y * fb_stride + x] = BG_COL;
    console_y -= 18;
}
static void console_newline(void)
{
    console_x = 16;
    console_y += 18;
    if (console_y > 570) console_scroll();
}
static void console_clear_eol(void)
{
    for (int y = console_y; y < console_y + 18 && y < 600; y++)
        for (int x = console_x; x < 800; x++)
            fb[y * fb_stride + x] = BG_COL;
}
void x64_console_byte(uint8_t c)
{
    static int vga_x, vga_y;
    if (!fb) {
        volatile uint16_t *vga = (volatile uint16_t *)(uintptr_t)0xb8000;
        if (c == '\n') { vga_x = 0; if (++vga_y == 25) vga_y = 0; return; }
        if (c == '\r') return;
        if (c >= 32 && c < 127) {
            vga[vga_y * 80 + vga_x] = (uint16_t)(0x0fu << 8) | c;
            if (++vga_x == 80) { vga_x = 0; if (++vga_y == 25) vga_y = 0; }
        }
        return;
    }
    draw_cursor(0);
    if (ansi_state == 1) {
        if (c == '[') { ansi_state = 2; ansi_p1 = 0; ansi_p2 = 0; ansi_has_p2 = 0; }
        else ansi_state = 0;
        draw_cursor(1);
        return;
    }
    if (ansi_state == 2) {
        if (c >= '0' && c <= '9') {
            if (ansi_has_p2) ansi_p2 = ansi_p2 * 10 + (c - '0');
            else ansi_p1 = ansi_p1 * 10 + (c - '0');
            return;
        }
        if (c == ';') { ansi_has_p2 = 1; return; }
        ansi_state = 0;
        if (c == 'K') {
            console_clear_eol();
        } else if (c == 'J' && ansi_p1 == 2) {
            for (int y = 52; y < 600; y++)
                for (int x = 0; x < 800; x++)
                    fb[y * fb_stride + x] = BG_COL;
            console_x = 16; console_y = 52;
        } else if (c == 'H' || c == 'f') {
            int row = ansi_p1 > 0 ? ansi_p1 - 1 : 0;
            int col = ansi_p2 > 0 ? ansi_p2 - 1 : 0;
            console_y = 52 + row * 18;
            console_x = 16 + col * 12;
            if (console_y > 570) console_y = 570;
            if (console_x > 770) console_x = 770;
        } else if (c == 'C') {
            int n = ansi_p1 ? ansi_p1 : 1;
            console_x += n * 12;
            if (console_x > 772) console_x = 772;
        } else if (c == 'D') {
            int n = ansi_p1 ? ansi_p1 : 1;
            console_x -= n * 12;
            if (console_x < 16) console_x = 16;
        } else if (c == 'm') {
            int code = ansi_has_p2 ? ansi_p2 : ansi_p1;
            if (code == 0 || code == 39) fg_col = FG_COL;
            else if (code == 31 || code == 91) fg_col = 0xff7b72u;
            else if (code == 32 || code == 92) fg_col = 0x7ee787u;
            else if (code == 33 || code == 93) fg_col = 0xf2cc60u;
            else if (code == 34 || code == 94) fg_col = 0x79c0ffu;
            else if (code == 36 || code == 96) fg_col = 0x76e4f7u;
        }
        draw_cursor(1);
        return;
    }
    if (c == 0x1b) { ansi_state = 1; draw_cursor(1); return; }
    if (c == '\r') { console_x = 16; draw_cursor(1); return; }
    if (c == '\n') { console_newline(); draw_cursor(1); return; }
    if (c == '\b' || c == 0x7f) {
        if (console_x >= 28) console_x -= 12;
        draw_cursor(1);
        return;
    }
    if (c == '\t') {
        int next = ((console_x - 16) / 48 + 1) * 48 + 16;
        console_x = next < 772 ? next : 772;
        draw_cursor(1);
        return;
    }
    if (c >= 32 && c < 127) {
        if (console_x > 770) console_newline();
        draw_glyph(console_x, console_y, c, fg_col);
        console_x += 12;
    }
    draw_cursor(1);
}

/* PS/2 Set-1 scancode polling for interactive blue-screen keyboard input. */
static uint8_t kbd_q[32];
static uint8_t kbd_r, kbd_w;
static int kbd_shift, kbd_ctrl, kbd_caps, kbd_ext;

static void kbd_push(uint8_t b)
{
    uint8_t next = (uint8_t)((kbd_w + 1) & 31);
    if (next != kbd_r) { kbd_q[kbd_w] = b; kbd_w = next; }
}
static void kbd_push_str(const char *s) { while (*s) kbd_push((uint8_t)*s++); }

/* Firmware does not consistently leave the virtual PS/2 keyboard scanning
 * after an EFI handoff.  VMware in particular may expose set 2 at this
 * point; select set 1 because the compatibility console decodes set 1. */
static int kbd_wait_input_empty(void)
{
    for (uint32_t n = 0; n < 100000u; n++)
        if (!(inb(0x64) & 2u)) return 1;
    return 0;
}
static void kbd_drain_output(void)
{
    for (uint32_t n = 0; n < 64 && (inb(0x64) & 1u); n++)
        (void)inb(0x60);
}
static int kbd_send(uint8_t value)
{
    if (!kbd_wait_input_empty()) return 0;
    outb(0x60, value);
    for (uint32_t n = 0; n < 100000u; n++) {
        if (!(inb(0x64) & 1u)) continue;
        uint8_t reply = inb(0x60);
        if (reply == 0xfau) return 1;   /* ACK */
        if (reply == 0xfeu) {           /* RESEND once */
            if (!kbd_wait_input_empty()) return 0;
            outb(0x60, value);
        } else if (reply == 0xfcu || reply == 0xfdu) {
            return 0;
        }
    }
    return 0;
}
static void kbd_init(void)
{
    kbd_drain_output();
    if (kbd_wait_input_empty()) outb(0x64, 0xae); /* enable first PS/2 port */
    kbd_drain_output();
    (void)kbd_send(0xf5); /* disable scanning while selecting the scan set */
    if (kbd_send(0xf0)) (void)kbd_send(0x01); /* set-1 scan codes */
    (void)kbd_send(0xf4); /* enable scanning */
    kbd_drain_output();
}

static void kbd_poll_hw(void)
{
    static const char norm[128] = {
        0, 27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
        'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s',
        'd','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v',
        'b','n','m',',','.','/',0,'*',0,' '
    };
    static const char shft[128] = {
        0, 27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
        'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S',
        'D','F','G','H','J','K','L',':','"','~',0,'|','Z','X','C','V',
        'B','N','M','<','>','?',0,'*',0,' '
    };
    while (inb(0x64) & 1) {
        uint8_t st = inb(0x64);
        uint8_t sc = inb(0x60);
        if (st & 0x20) continue; /* mouse byte */
        if (sc == 0xe0) { kbd_ext = 1; continue; }
        int rel = sc & 0x80;
        uint8_t code = sc & 0x7f;
        if (kbd_ext) {
            kbd_ext = 0;
            if (rel) continue;
            if (code == 0x48) kbd_push_str("\x1b[A");
            else if (code == 0x50) kbd_push_str("\x1b[B");
            else if (code == 0x4d) kbd_push_str("\x1b[C");
            else if (code == 0x4b) kbd_push_str("\x1b[D");
            else if (code == 0x47) kbd_push_str("\x1b[H");
            else if (code == 0x4f) kbd_push_str("\x1b[F");
            else if (code == 0x53) kbd_push_str("\x1b[3~");
            else if (code == 0x1c) kbd_push('\n');
            continue;
        }
        if (code == 0x2a || code == 0x36) { kbd_shift = !rel; continue; }
        if (code == 0x1d) { kbd_ctrl = !rel; continue; }
        if (code == 0x3a && !rel) { kbd_caps = !kbd_caps; continue; }
        if (rel) continue;
        char ch = kbd_shift ? shft[code] : norm[code];
        if (!ch) continue;
        if (kbd_caps && ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        else if (kbd_caps && ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (kbd_ctrl && ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 1);
        else if (kbd_ctrl && ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 1);
        kbd_push((uint8_t)ch);
    }
}
int x64_kbd_ready(void)
{
    kbd_poll_hw();
    return kbd_r != kbd_w;
}
uint8_t x64_kbd_getc(void)
{
    kbd_poll_hw();
    uint8_t c = kbd_q[kbd_r];
    kbd_r = (uint8_t)((kbd_r + 1) & 31);
    return c;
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
    if (!boot_gop && !vmware_svga_console()) {
        /* BGA is QEMU-specific. Never write its assumed aperture on VMware
         * or unknown hardware: retain a visible VGA diagnostic instead. */
        vga_text_clear();
        return;
    }
    for (uint32_t y = 0; y < fb_h; y++)
        for (uint32_t x = 0; x < fb_w; x++)
            fb[y * fb_stride + x] = y < 38 ? 0x183d64 : 0x071526;
    console_x = 16;
    console_y = 12;
    console_write("KIWI64  COMPATIBILITY CONSOLE");
    console_x = 16;
    console_y = 52;
}
extern void x64_cpu_init(uint64_t kernel_rsp0);
extern int x64_compat_elf_start(uint32_t mbi_addr);
static uint8_t x64_kernel_stack[16384] __attribute__((aligned(16)));
uint64_t x64_total_ram_bytes = 128ull * 1024 * 1024;
uint8_t x64_vga_font[4096];
static int fb_gfx_active;

static void capture_vga_font(void)
{
    uint8_t s2, s4, g4, g5, g6;
    outb(0x3C4, 2); s2 = inb(0x3C5);
    outb(0x3C4, 4); s4 = inb(0x3C5);
    outb(0x3CE, 4); g4 = inb(0x3CF);
    outb(0x3CE, 5); g5 = inb(0x3CF);
    outb(0x3CE, 6); g6 = inb(0x3CF);
    outb(0x3C4, 2); outb(0x3C5, 0x04);
    outb(0x3C4, 4); outb(0x3C5, 0x07);
    outb(0x3CE, 4); outb(0x3CF, 0x02);
    outb(0x3CE, 5); outb(0x3CF, 0x00);
    outb(0x3CE, 6); outb(0x3CF, 0x04);
    volatile uint8_t *m = (volatile uint8_t *)(uintptr_t)0xA0000;
    for (int c = 0; c < 256; c++)
        for (int r = 0; r < 16; r++)
            x64_vga_font[c * 16 + r] = m[c * 32 + r];
    outb(0x3C4, 2); outb(0x3C5, s2);
    outb(0x3C4, 4); outb(0x3C5, s4);
    outb(0x3CE, 4); outb(0x3CF, g4);
    outb(0x3CE, 5); outb(0x3CF, g5);
    outb(0x3CE, 6); outb(0x3CF, g6);
}

int x64_fb_set_mode(uint32_t w, uint32_t h, uint32_t bpp)
{
    if (!w || !h || w > 1920 || h > 1080) return -1;
    if (!bpp) bpp = 32;
    vbe_write(VBE_ENABLE, 0);
    vbe_write(VBE_XRES, (uint16_t)w);
    vbe_write(VBE_YRES, (uint16_t)h);
    vbe_write(VBE_BPP, (uint16_t)bpp);
    vbe_write(VBE_VIRT_W, (uint16_t)w);
    vbe_write(VBE_XOFF, 0);
    vbe_write(VBE_YOFF, 0);
    vbe_write(VBE_ENABLE, VBE_ENABLED | VBE_LFB);
    fb_w = w; fb_h = h; fb_gfx_active = 1;
    return 0;
}

void x64_fb_text_mode(void)
{
    fb_gfx_active = 0;
    fb_w = 800; fb_h = 600;
    bga_console();
}

uint32_t x64_fb_width(void) { return fb_w; }
uint32_t x64_fb_height(void) { return fb_h; }
int x64_fb_is_gfx(void) { return fb_gfx_active; }

static void sod_rect(uint32_t *px, int x, int y, int w, int h, uint32_t col)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if (x + i >= 0 && x + i < 800 && y + j >= 0 && y + j < 600)
                px[(y + j) * fb_stride + (x + i)] = col;
}

static void sod_text(uint32_t *px, int x, int y, const char *s, uint32_t col, int scale)
{
    for (; s && *s; s++, x += 8 * scale) {
        uint8_t ch = (uint8_t)*s;
        for (int r = 0; r < 16; r++) {
            uint8_t bits = x64_vga_font[ch * 16 + r];
            for (int c = 0; c < 8; c++) {
                if (!(bits & (0x80u >> c))) continue;
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++) {
                        int px_x = x + c * scale + sx;
                        int px_y = y + r * scale + sy;
                        if (px_x >= 0 && px_x < 800 && px_y >= 0 && px_y < 600)
                            px[px_y * fb_stride + px_x] = col;
                    }
            }
        }
    }
}

static void fmt_hex64(char *out, const char *pfx, uint64_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    int p = 0;
    while (pfx[p]) { out[p] = pfx[p]; p++; }
    out[p++] = '0'; out[p++] = 'x';
    for (int s = 60; s >= 0; s -= 4) out[p++] = hex[(v >> s) & 0xf];
    out[p] = 0;
}

void x64_sod64_panic(uint64_t vec, uint64_t rip, uint64_t cr2)
{
    x64_fb_set_mode(800, 600, 32);
    uint32_t *px = (uint32_t *)(uintptr_t)FB_PHYS;
    /* Modern blue-red gradient backdrop */
    for (int y = 0; y < 600; y++) {
        uint32_t r = (uint32_t)(34 - (y * 24) / 600);
        uint32_t g = (uint32_t)(10 + (y * 12) / 600);
        uint32_t b = (uint32_t)(28 + (y * 36) / 600);
        uint32_t col = (r << 16) | (g << 8) | b;
        for (int x = 0; x < 800; x++) px[y * fb_stride + x] = col;
    }
    /* Modern compatibility-style card with blue-red accents */
    sod_rect(px, 72, 76, 656, 448, 0x111827u);
    sod_rect(px, 72, 76, 656, 5, 0xe11d48u);
    sod_rect(px, 72, 519, 656, 5, 0x2563ebu);

    sod_text(px, 108, 112, ":(  SOD64 Protected Mode Fault", 0xf8fafcu, 2);
    sod_text(px, 108, 162, "Kiwi x86_64 kernel halted to protect system integrity.", 0xcbd5e1u, 1);

    char line1[64], line2[64], line3[64];
    fmt_hex64(line1, "VECTOR : ", vec);
    fmt_hex64(line2, "RIP    : ", rip);
    fmt_hex64(line3, "CR2    : ", cr2);
    sod_rect(px, 108, 200, 584, 96, 0x0b1220u);
    sod_text(px, 124, 214, line1, 0xfb7185u, 1);
    sod_text(px, 124, 238, line2, 0x93c5fdu, 1);
    sod_text(px, 124, 262, line3, 0x93c5fdu, 1);

    /* Diagnostic QR-style badge */
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 7; c++)
            if (((r * 7 + c + (int)vec) & 1) || r == 0 || r == 6 || c == 0 || c == 6)
                sod_rect(px, 108 + c * 10, 328 + r * 10, 8, 8, ((r + c) & 1) ? 0xe11d48u : 0x3b82f6u);
    sod_text(px, 198, 336, "Stop code: KIWI_X64_SOD64_EXCEPTION", 0xf1f5f9u, 1);
    sod_text(px, 198, 360, "Driver: sod64 (Protected Mode Watchdog)", 0x94a3b8u, 1);
    sod_text(px, 198, 384, "Reboot QEMU to restart the compatibility session.", 0x94a3b8u, 1);

    serial_write("\n[SOD64] Protected Mode Fault\n");
    serial_write(line1); serial_write("\n");
    serial_write(line2); serial_write("\n");
    serial_write(line3); serial_write("\n");
    for (;;) __asm__ volatile ("cli; hlt");
}

struct x64_input_event {
    uint32_t time_ms;
    uint16_t type;
    uint16_t code;
    int32_t  value;
    int32_t  dx, dy;
    uint32_t buttons;
    uint32_t ch;
};

static int mouse_cycle;
static uint8_t mouse_pkt[3];
static int in_ext, in_shift, in_ctrl, in_alt, in_caps;

static void ps2_wait_write(void)
{
    for (int i = 0; i < 100000; i++)
        if (!(inb(0x64) & 2)) return;
}
static void ps2_wait_read(void)
{
    for (int i = 0; i < 100000; i++)
        if (inb(0x64) & 1) return;
}

static void mouse_cmd(uint8_t v)
{
    ps2_wait_write(); outb(0x64, 0xD4);
    ps2_wait_write(); outb(0x60, v);
    ps2_wait_read(); (void)inb(0x60);
}

void x64_input_open(void)
{
    mouse_cycle = 0;
    while (inb(0x64) & 1) (void)inb(0x60);
    ps2_wait_write(); outb(0x64, 0xA8); /* enable auxiliary port */
    ps2_wait_write(); outb(0x64, 0x20);
    ps2_wait_read();
    uint8_t cfg = inb(0x60);
    cfg &= (uint8_t)~0x33;              /* kbd/aux clocks on, polling mode (no IRQs) */
    ps2_wait_write(); outb(0x64, 0x60);
    ps2_wait_write(); outb(0x60, cfg);
    mouse_cmd(0xF6);                    /* defaults */
    mouse_cmd(0xF4);                    /* start streaming */
}

static inline uint64_t rdtsc_main(void)
{
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

int x64_input_poll(struct x64_input_event *ev, int timeout_ms)
{
    static const char norm[128] = {
        0, 27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
        'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s',
        'd','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v',
        'b','n','m',',','.','/',0,'*',0,' '
    };
    static const char shft[128] = {
        0, 27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
        'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S',
        'D','F','G','H','J','K','L',':','"','~',0,'|','Z','X','C','V',
        'B','N','M','<','>','?',0,'*',0,' '
    };
    uint64_t deadline = timeout_ms > 0 ? rdtsc_main() + (uint64_t)timeout_ms * 1000000ull : 0;
    for (;;) {
        while (inb(0x64) & 1) {
            uint8_t st = inb(0x64);
            uint8_t b = inb(0x60);
            uint32_t tms = (uint32_t)(rdtsc_main() / 1000000ull);
            if (st & 0x20) {
                if (mouse_cycle == 0 && !(b & 0x08)) continue;
                mouse_pkt[mouse_cycle++] = b;
                if (mouse_cycle == 3) {
                    mouse_cycle = 0;
                    if (mouse_pkt[0] & 0xC0) continue;
                    int32_t dx = (int32_t)mouse_pkt[1] - (int32_t)((mouse_pkt[0] << 4) & 0x100);
                    int32_t dy = (int32_t)mouse_pkt[2] - (int32_t)((mouse_pkt[0] << 3) & 0x100);
                    ev->time_ms = tms;
                    ev->type = 2; /* EV_MOUSE */
                    ev->code = 0;
                    ev->value = 0;
                    ev->dx = dx;
                    ev->dy = -dy;
                    ev->buttons = (uint32_t)(mouse_pkt[0] & 7);
                    ev->ch = 0;
                    return 1;
                }
                continue;
            }
            if (b == 0xE0) { in_ext = 1; continue; }
            int rel = (b & 0x80) != 0;
            uint16_t code = (uint16_t)(b & 0x7f);
            if (in_ext) {
                in_ext = 0;
                code |= 0x100;
            }
            if (code == 0x2a || code == 0x36) in_shift = !rel;
            else if (code == 0x1d || code == 0x11d) in_ctrl = !rel;
            else if (code == 0x38 || code == 0x138) in_alt = !rel;
            else if (code == 0x3a && !rel) in_caps = !in_caps;
            uint32_t mods = (in_shift ? 1u : 0u) | (in_ctrl ? 2u : 0u) | (in_alt ? 4u : 0u);
            uint32_t ch = 0;
            if (!rel && !(code & 0x100) && code < 128) {
                char c = in_shift ? shft[code] : norm[code];
                if (c) {
                    if (in_caps && c >= 'a' && c <= 'z') c -= 'a' - 'A';
                    else if (in_caps && c >= 'A' && c <= 'Z') c += 'a' - 'A';
                    if (in_ctrl && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 1);
                    ch = (uint32_t)(uint8_t)c;
                }
            }
            ev->time_ms = tms;
            ev->type = 1; /* EV_KEY */
            ev->code = code;
            ev->value = rel ? 0 : 1;
            ev->dx = 0; ev->dy = 0;
            ev->buttons = mods;
            ev->ch = ch;
            return 1;
        }
        if (timeout_ms < 0) return 0;
        if (timeout_ms > 0 && rdtsc_main() >= deadline) return 0;
        __asm__ volatile ("pause");
    }
}

struct mb_mmap_ent {
    uint32_t size;
    uint64_t addr;
    uint64_t len;
    uint32_t type;
} __attribute__((packed));

struct mb_boot_info {
    uint32_t flags, mem_lower, mem_upper, boot_device, cmdline;
    uint32_t mods_count, mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length, mmap_addr;
} __attribute__((packed));

static void detect_ram(uint32_t mbi_addr)
{
    const struct mb_boot_info *mb = (const struct mb_boot_info *)(uintptr_t)mbi_addr;
    const uint64_t max_ram = 16ull * 1024 * 1024 * 1024;
    uint64_t total = 0;
    if (mb->flags & 0x40) {
        uint32_t off = 0;
        while (off + 4 < mb->mmap_length) {
            const struct mb_mmap_ent *e = (const struct mb_mmap_ent *)(uintptr_t)(mb->mmap_addr + off);
            if (e->type == 1) total += e->len;
            off += e->size + 4;
        }
    } else if (mb->flags & 0x01) {
        total = ((uint64_t)mb->mem_lower + (uint64_t)mb->mem_upper) * 1024ull;
    }
    if (total > max_ram) total = max_ram;
    if (total > 0) x64_total_ram_bytes = total;
}

static void print_ram_banner(void)
{
    uint64_t mb = (x64_total_ram_bytes + 1048575ull) / 1048576ull;
    char buf[64];
    const char *pfx = "Initialized ..................... ";
    int p = 0;
    while (pfx[p]) { buf[p] = pfx[p]; p++; }
    uint64_t val = mb;
    char unit = 'M';
    if (mb >= 1024 && (mb % 1024) == 0) { val = mb / 1024; unit = 'G'; }
    char tmp[16];
    int n = 0;
    do { tmp[n++] = (char)('0' + (val % 10)); val /= 10; } while (val > 0);
    while (n > 0) buf[p++] = tmp[--n];
    buf[p++] = unit;
    buf[p++] = ' '; buf[p++] = 'R'; buf[p++] = 'A'; buf[p++] = 'M'; buf[p++] = '\n'; buf[p] = 0;
    serial_write(buf);
}

static void x64_boot_framebuffer(uint32_t mbi_addr)
{
    const uint8_t *mb = (const uint8_t *)(uintptr_t)mbi_addr;
    uint32_t flags = *(const uint32_t *)(mb + 0);
    if (!(flags & (1u << 12))) return;
    uint64_t addr = *(const uint64_t *)(mb + 88);
    uint32_t pitch = *(const uint32_t *)(mb + 96);
    uint32_t width = *(const uint32_t *)(mb + 100);
    uint32_t height = *(const uint32_t *)(mb + 104);
    uint8_t bpp = *(const uint8_t *)(mb + 108);
    if (!addr || !pitch || !width || !height || bpp != 32 || addr >= (16ull << 30))
        return;
    fb = (uint32_t *)(uintptr_t)addr;
    fb_stride = pitch / 4;
    fb_w = width;
    fb_h = height;
    boot_gop = 1;
}

void kmain64(uint32_t multiboot_info)
{
    serial_init();
    serial_write("KIWI64: entered x86_64 kernel\n");
    x64_boot_framebuffer(multiboot_info);
    x64_cpu_init((uint64_t)(uintptr_t)x64_kernel_stack + sizeof x64_kernel_stack);
    kbd_init();
    detect_ram(multiboot_info);
    capture_vga_font();
    bga_console();
    print_ram_banner();
    serial_write("KIWI64 KERNEL: LONG MODE ACTIVE\n");
    serial_write("LOADING I386 ELF COMPATIBILITY MODULE: ");
    if (!x64_compat_elf_start(multiboot_info))
        serial_write("NO VALID MODULE\n");
    for (;;) __asm__ volatile ("hlt");
}
