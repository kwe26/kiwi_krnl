/*
 * Kernel panic: the blue screen.
 *
 * kpanic() stops the machine with a full-screen report in VGA text mode
 * (switching back from graphics if the desktop was running): STOP code,
 * four parameters, the faulting function, CPU registers, the current
 * process, memory state, a symbolized stack trace and the last lines of
 * the kernel log.  The same report goes to COM1 so headless runs see it.
 * Afterwards it waits for a key (or serial byte) and reboots, reboots after
 * a timeout, or halts, as chosen by panic= on the command line.
 */
#include "kernel.h"

#define VGA_W 80
#define VGA_H 25
#define COM1  0x3F8
#define BSOD_ATTR  0x1F    /* bright white on blue */
#define TITLE_ATTR 0x71    /* blue on light grey */
#define DIM_ATTR   0x17    /* grey on blue */

/* kernel symbol table, generated at link time (see Makefile: ksyms) */
extern const uint32_t ksym_count __attribute__((weak));
extern const uint32_t ksym_addr[] __attribute__((weak));
extern const char ksym_names[] __attribute__((weak));
extern const uint32_t ksym_name_off[] __attribute__((weak));
extern char kernel_start[], kernel_text_end[];

static const struct { uint32_t code; const char *name; } stop_names[] = {
    { KP_KERNEL_PANIC,             "KERNEL_PANIC" },
    { KP_BAD_BOOT,                 "INACCESSIBLE_BOOT_ENVIRONMENT" },
    { KP_MEMORY_MANAGEMENT,        "MEMORY_MANAGEMENT" },
    { KP_NO_MEMORY,                "NO_MEMORY" },
    { KP_KERNEL_PAGE_FAULT,        "PAGE_FAULT_IN_KERNEL_MODE" },
    { KP_ZRAM_CORRUPTION,          "ZRAM_POOL_CORRUPTION" },
    { KP_UNEXPECTED_KERNEL_TRAP,   "UNEXPECTED_KERNEL_MODE_TRAP" },
    { KP_SCHEDULER_FAULT,          "SCHEDULER_FAULT" },
    { KP_MANUALLY_INITIATED_CRASH, "MANUALLY_INITIATED_CRASH" },
    { KP_CRITICAL_PROCESS_DIED,    "CRITICAL_PROCESS_DIED" },
    { KP_KJS_EXCEPTION,             "UNHANDLED_KJS_EXCEPTION" },
    { KP_GPU_DRIVER_FAILED,         "GPU_DRIVER_FAILED" },
    { KP_LOGON_DUPLICATE,           "CRITICAL_LOGON_SESSION" },
    { KP_DOUBLE_DESKIE,             "DOUBLE_DESKIE_SESSION" },
};

int kpanic_active;
static int row;
static volatile uint16_t *const vga = (volatile uint16_t *)0xB8000;

const char *kpanic_name(uint32_t code)
{
    for (size_t i = 0; i < sizeof stop_names / sizeof stop_names[0]; i++)
        if (stop_names[i].code == code)
            return stop_names[i].name;
    return "UNKNOWN_BUG_CHECK";
}

/* nearest kernel function at or below addr */
const char *ksym_lookup(uint32_t addr, uint32_t *off)
{
    if (!&ksym_count || !ksym_count || addr < (uint32_t)kernel_start ||
        addr >= (uint32_t)kernel_text_end)
        return 0;
    uint32_t lo = 0, hi = ksym_count;
    while (hi - lo > 1) {
        uint32_t mid = (lo + hi) / 2;
        if (ksym_addr[mid] <= addr) lo = mid;
        else hi = mid;
    }
    if (ksym_addr[lo] > addr)
        return 0;
    *off = addr - ksym_addr[lo];
    return ksym_names + ksym_name_off[lo];
}

static void sym(char *buf, size_t n, uint32_t addr)
{
    uint32_t off;
    const char *s = ksym_lookup(addr, &off);
    if (s)
        ksnprintf(buf, n, "%s+0x%x", s, off);
    else
        ksnprintf(buf, n, "?");
}

/* ---- output: raw serial and raw VGA, nothing that could re-enter ---- */
static void ser_putc(char c)
{
    for (int i = 0; i < 100000 && !(inb(COM1 + 5) & 0x20); i++)
        ;
    outb(COM1, (uint8_t)c);
}

static void ser_puts(const char *s)
{
    for (; *s; s++) {
        if (*s == '\n')
            ser_putc('\r');
        ser_putc(*s);
    }
}

static void put_at(int y, int x, const char *s, uint8_t a)
{
    for (; *s && x < VGA_W; s++, x++)
        vga[y * VGA_W + x] = (uint16_t)((uint8_t)*s | a << 8);
}

/* one report line: to the screen (if bsod) and to serial */
static void line_a(int bsod, uint8_t a, const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (!bsod) {                /* text panic: the console mirrors to serial */
        console_write(buf, strlen(buf));
        console_write("\n", 1);
        return;
    }
    if (row < VGA_H - 1)
        put_at(row++, 2, buf, a);
    ser_puts(buf);
    ser_puts("\n");
}
#define line(bsod, ...) line_a(bsod, BSOD_ATTR, __VA_ARGS__)

static void bsod_clear(void)
{
    fb_text_mode();             /* leave graphics: restore VGA regs + font */
    console_shadow(0);
    for (int i = 0; i < VGA_W * VGA_H; i++)
        vga[i] = (uint16_t)(' ' | BSOD_ATTR << 8);
    outb(0x3D4, 0x0A);          /* hide the hardware cursor */
    outb(0x3D5, 0x20);
}

/* last n lines of the kernel log, ANSI escapes stripped */
static void log_tail(int bsod, int n)
{
    static char buf[2048];
    uint32_t total = klog_len();
    uint32_t start = total > sizeof buf ? total - sizeof buf : 0;
    uint32_t len = klog_read(buf, start, sizeof buf);
    /* strip escapes in place */
    uint32_t w = 0;
    for (uint32_t i = 0; i < len; i++) {
        if (buf[i] == '\033') {
            while (i < len && !((buf[i] >= 'a' && buf[i] <= 'z') || (buf[i] >= 'A' && buf[i] <= 'Z')))
                i++;
            continue;
        }
        if (buf[i] != '\r')
            buf[w++] = buf[i];
    }
    while (w && buf[w - 1] == '\n')
        w--;
    /* find the start of the n-th last line */
    uint32_t s = w;
    for (int k = 0; k < n && s > 0; ) {
        s--;
        if (buf[s] == '\n' && ++k == n) { s++; break; }
    }
    while (s < w) {
        char ln[77];
        int l = 0;
        while (s < w && buf[s] != '\n') {
            if (l < 76)
                ln[l++] = buf[s];
            s++;
        }
        ln[l] = 0;
        s++;
        line_a(bsod, DIM_ATTR, "  %s", ln);
    }
}

/* ---- waiting with interrupts off ---- */
static int key_or_serial(void)
{
    uint8_t st = inb(0x64);
    if (st & 1) {
        uint8_t sc = inb(0x60);
        if (!(st & 0x20) && sc < 0x80 && sc != 0x1D && sc != 0x46)
            return 1;
    }
    if (inb(COM1 + 5) & 1) {
        inb(COM1);
        return 1;
    }
    return 0;
}

/* interrupts are off, so count wall-clock seconds on the CMOS clock */
static uint8_t rtc_seconds(void)
{
    outb(0x70, 0x0A);
    while (inb(0x71) & 0x80)            /* update in progress */
        outb(0x70, 0x0A);
    outb(0x70, 0x00);
    return inb(0x71);
}

static __attribute__((noreturn)) void reboot(void)
{
    ser_puts("Rebooting...\n");
    for (int i = 0; i < 100000 && (inb(0x64) & 2); i++)
        ;
    outb(0x64, 0xFE);                           /* 8042 reset line */
    struct { uint16_t lim; uint32_t base; } __attribute__((packed)) null_idt = { 0, 0 };
    __asm__ volatile("lidt %0; int3" :: "m"(null_idt));   /* triple fault */
    for (;;)
        hlt();
}

/* status lines after the report: serial (blue screen) or the console */
static void status(int bsod, const char *m)
{
    if (bsod)
        ser_puts(m);
    else
        console_write(m, strlen(m));
}

static __attribute__((noreturn)) void finish(int bsod)
{
    char v[16];
    int action = KP_ACTION_KEY;
    if (cmdline_get("panic", v, sizeof v)) {
        if (strcmp(v, "halt") == 0) action = KP_ACTION_HALT;
        else if (v[0] >= '1' && v[0] <= '9') action = (int)cmdline_atou(v);
    }
    while (key_or_serial())                     /* drain stale input */
        ;
    if (action == KP_ACTION_HALT) {
        if (bsod) put_at(VGA_H - 1, 2, "System halted.", BSOD_ATTR);
        status(bsod, "System halted.\n");
        for (;;)
            hlt();
    }
    if (action == KP_ACTION_KEY) {
        if (bsod) put_at(VGA_H - 1, 2, "Press any key to restart your computer _", BSOD_ATTR);
        status(bsod, "Press any key to restart your computer.\n");
        while (!key_or_serial())
            ;
        reboot();
    }
    int left = action;
    uint8_t last = rtc_seconds();
    char msg[64];
    status(bsod, "Restarting automatically...\n");
    while (left > 0) {
        if (bsod) {
            ksnprintf(msg, sizeof msg, "Restarting in %d seconds, or press any key...  ", left);
            put_at(VGA_H - 1, 2, msg, BSOD_ATTR);
        }
        uint8_t now = rtc_seconds();
        if (now != last) {
            last = now;
            left--;
        }
        if (key_or_serial())
            break;
    }
    reboot();
}

static inline uint32_t read_cr0(void) { uint32_t v; __asm__ volatile("mov %%cr0,%0" : "=r"(v)); return v; }
static inline uint32_t read_cr4(void) { uint32_t v; __asm__ volatile("mov %%cr4,%0" : "=r"(v)); return v; }

static int kaddr_ok(uint32_t a)
{
    return a >= 0x1000 && a < pmm_max_frame * PAGE_SIZE && !(a & 3);
}

void kpanic(uint32_t code, struct regs *r, const char *fmt, ...)
{
    char msg[256];
    va_list ap;
    cli();
    va_start(ap, fmt);
    kvsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    if (kpanic_active++) {          /* panic while panicking: just say so */
        ser_puts("\n*** NESTED PANIC: ");
        ser_puts(msg);
        ser_puts("\n");
        for (;;)
            hlt();
    }

    /* without a trap frame, describe our caller */
    struct regs here;
    int have_regs = r != 0;
    if (!r) {
        memset(&here, 0, sizeof here);
        here.eip = (uint32_t)__builtin_return_address(0);
        here.ebp = *(uint32_t *)__builtin_frame_address(0);   /* caller's frame */
        __asm__ volatile("mov %%esp,%0" : "=r"(here.useresp));
        here.cs = KCODE_SEL;
        here.ds = here.es = here.ss = KDATA_SEL;
        __asm__ volatile("pushf; pop %0" : "=r"(here.eflags));
        r = &here;
    }
    uint32_t p[4] = { 0, 0, 0, 0 };
    if (code == KP_KERNEL_PAGE_FAULT) {
        p[0] = read_cr2(); p[1] = r->err; p[2] = r->eip;
    } else if (code == KP_UNEXPECTED_KERNEL_TRAP) {
        p[0] = r->int_no; p[1] = r->err; p[2] = r->eip;
    } else if (code == KP_MANUALLY_INITIATED_CRASH || code == KP_CRITICAL_PROCESS_DIED) {
        p[0] = current ? (uint32_t)current->pid : 0;
        p[1] = r->eip;
    } else {
        p[0] = r->eip;
    }

    char fn[64];
    sym(fn, sizeof fn, r->eip);
    char v[8];
    int rsod = code == KP_KJS_EXCEPTION || code == KP_GPU_DRIVER_FAILED || code == KP_CRITICAL_PROCESS_DIED || code == KP_LOGON_DUPLICATE || code == KP_DOUBLE_DESKIE;
    int bsod = !(cmdline_get("bsod", v, sizeof v) && (strcmp(v, "off") == 0 || strcmp(v, "0") == 0));

    if (bsod) {
        ser_puts("\n\n*** KERNEL PANIC: ");
        ser_puts(msg);
        ser_puts("\n");
        bsod_clear();
        put_at(1, (VGA_W - 8) / 2, rsod ? "  RSOD  " : "  Kiwi  ", rsod ? 0xCF : TITLE_ATTR);
    } else {
        fb_text_mode();
        static const char hdr[] = "\n\033[1;31m*** KERNEL PANIC: ";
        console_write(hdr, sizeof hdr - 1);
        console_write(msg, strlen(msg));
        console_write("\033[0m\n", 5);
    }
    row = 3;
    line(bsod, "A fatal exception has occurred at %08x in %s.", r->eip, fn);
    line(bsod, "Kiwi has been stopped to prevent damage to your data.");
    row++;
    line(bsod, "*** STOP: 0x%08X (0x%08X,0x%08X,0x%08X,0x%08X)", code, p[0], p[1], p[2], p[3]);
    line(bsod, "%s", kpanic_name(code));
    line(bsod, "%s", msg);
    row++;
    uint32_t esp = (r->cs & 3) ? r->useresp : have_regs ? (uint32_t)&r->useresp : r->useresp;
    line(bsod, "EAX=%08x EBX=%08x ECX=%08x EDX=%08x ESI=%08x EDI=%08x",
         r->eax, r->ebx, r->ecx, r->edx, r->esi, r->edi);
    line(bsod, "EBP=%08x ESP=%08x EIP=%08x EFL=%08x CS=%04x DS=%04x",
         r->ebp, esp, r->eip, r->eflags, r->cs & 0xFFFF, r->ds & 0xFFFF);
    line(bsod, "CR0=%08x CR2=%08x CR3=%08x CR4=%08x  INT=%02x ERR=%08x",
         read_cr0(), read_cr2(), read_cr3(), read_cr4(), have_regs ? r->int_no : 0, r->err);
    uint32_t up = ticks / HZ;
    uint32_t heap_total = 0, heap_used = 0;
    heap_stats(&heap_total, &heap_used);
    struct kiwi_kzstat z;
    zram_stat(&z);
    line(bsod, "Process: %s (pid %d)   Uptime: %02d:%02d:%02d   Kiwi " KIWI_RELEASE,
         current ? current->name : "kernel", current ? current->pid : 0,
         up / 3600, up / 60 % 60, up % 60);
    line(bsod, "Memory: %d/%d KB free, heap %d/%d KB, zram %d pages in %d KB",
         pmm_free_frames * 4, pmm_total_frames * 4, heap_used / 1024, heap_total / 1024,
         z.z_pages, z.z_bytes / 1024);
    row++;

    /* stack trace: the faulting function, then the saved-EBP chain */
    char fr[3][80];
    int nf = 0;
    uint32_t ebp = r->ebp, ret = r->eip;
    line(bsod, "Stack trace:");
    char out[160];
    out[0] = 0;
    for (int depth = 0; depth < 6; depth++) {
        if (depth > 0) {
            if (!kaddr_ok(ebp))
                break;
            ret = ((uint32_t *)ebp)[1];
            uint32_t next = ((uint32_t *)ebp)[0];
            if (ret < (uint32_t)kernel_start || ret >= (uint32_t)kernel_text_end)
                break;
            ebp = next <= ebp ? 0 : next;
        }
        char s[48];
        sym(s, sizeof s, ret);
        ksnprintf(fr[nf], sizeof fr[nf], "%08x %-25s", ret, s);
        if (++nf == 2 || depth == 5) {
            ksnprintf(out, sizeof out, "  %s%s", fr[0], nf > 1 ? fr[1] : "");
            line(bsod, "%s", out);
            nf = 0;
        }
    }
    if (nf)
        line(bsod, "  %s", fr[0]);
    row++;
    int room = VGA_H - 2 - row - 1;
    if (room > 0) {
        line(bsod, "Kernel log:");
        log_tail(bsod, room > 6 ? 6 : room);
    }
    klog_note(msg);             /* keep the reason in the log ring too */
    finish(bsod);
}
