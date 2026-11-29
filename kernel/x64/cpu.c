/* x86_64 protected execution state: GDT, TSS, and a complete IDT. */
#include <stdint.h>
#include <kiwi/abi64.h>

#define X64_KCODE 0x08
#define X64_TSS   0x18

struct x64_desc_ptr { uint16_t limit; uint64_t base; } __attribute__((packed));
struct x64_tss {
    uint32_t reserved0;
    uint64_t rsp0, rsp1, rsp2;
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3, iomap;
} __attribute__((packed));
struct x64_gate {
    uint16_t off0, selector;
    uint8_t ist, type;
    uint16_t off1;
    uint32_t off2, reserved;
} __attribute__((packed));

extern void x64_interrupt_return(void);
extern void x64_compat_int80(void);
extern void x64_console_byte(uint8_t c);
extern int x64_kbd_ready(void);
extern uint8_t x64_kbd_getc(void);
extern uint64_t x64_total_ram_bytes;
extern uint8_t x64_vga_font[4096];
extern int x64_fb_set_mode(uint32_t w, uint32_t h, uint32_t bpp);
extern void x64_fb_text_mode(void);
extern uint32_t x64_fb_width(void);
extern uint32_t x64_fb_height(void);
extern int x64_fb_is_gfx(void);
extern void x64_input_open(void);
extern int x64_input_poll(void *ev, int timeout_ms);
extern int32_t x64_gpu_ioctl(uint32_t cmd, uint32_t arg_va);
extern uint32_t x64_compat_brk, x64_compat_brk_floor, x64_compat_brk_limit;
extern void x64_enter_compat(uint32_t eip, uint32_t esp);
extern void x64_run_compat_child(uint32_t eip, uint32_t esp, uint64_t *saved_rsp, uint64_t *tss_rsp0);
extern void x64_leave_compat_child(uint64_t saved_rsp) __attribute__((noreturn));
extern void x64_compat_fault(void);
extern void x64_fault_vec14(void);
extern void x64_sod64_panic(uint64_t vec, uint64_t rip, uint64_t cr2);
extern uint64_t x64_pml4[], x64_pdpt[], x64_pd[], x64_pt_compat[];
static uint64_t gdt[8];
static struct x64_tss tss;
static struct x64_gate idt[256];

static void gate_set(struct x64_gate *g, uint64_t address, uint8_t type)
{
    g->off0 = (uint16_t)address;
    g->selector = X64_KCODE;
    g->ist = 0;
    g->type = type;
    g->off1 = (uint16_t)(address >> 16);
    g->off2 = (uint32_t)(address >> 32);
    g->reserved = 0;
}
static uint64_t tss_low(uint64_t base)
{
    return 0x0000890000000067ull |
           ((base & 0xffffffull) << 16) |
           ((base & 0xff000000ull) << 32);
}
static inline void load_gdt(const struct x64_desc_ptr *p)
{
    __asm__ volatile ("lgdt (%0)" :: "r"(p) : "memory");
}
static inline void load_idt(const struct x64_desc_ptr *p)
{
    __asm__ volatile ("lidt (%0)" :: "r"(p) : "memory");
}
static inline void load_tss(void)
{
    __asm__ volatile ("ltr %0" :: "r"((uint16_t)X64_TSS));
}

/* Called before any user process is entered.  The compatibility selectors
 * deliberately describe 32-bit code/data segments so old Kiwi binaries can
 * later return through iretq in compatibility mode. */
void x64_cpu_init(uint64_t kernel_rsp0)
{
    uint64_t base = (uint64_t)(uintptr_t)&tss;
    tss.rsp0 = kernel_rsp0;
    tss.iomap = sizeof tss;

    gdt[0] = 0;
    gdt[1] = 0x00af9a000000ffffull; /* kernel 64-bit code */
    gdt[2] = 0x00af92000000ffffull; /* kernel data */
    gdt[3] = tss_low(base);
    gdt[4] = base >> 32;
    gdt[5] = 0x00cffa000000ffffull; /* compat i386 user code, selector 0x2b */
    gdt[6] = 0x00cff2000000ffffull; /* user data, selector 0x33 */
    gdt[7] = 0x00affa000000ffffull; /* native x64 user code, selector 0x3b */

    for (int i = 0; i < 256; i++)
        gate_set(&idt[i], (uint64_t)(uintptr_t)x64_interrupt_return, 0x8e);
    gate_set(&idt[13], (uint64_t)(uintptr_t)x64_compat_fault, 0x8e);
    gate_set(&idt[14], (uint64_t)(uintptr_t)x64_fault_vec14, 0x8e);
    gate_set(&idt[0x80], (uint64_t)(uintptr_t)x64_compat_int80, 0xee); /* DPL 3 */

    struct x64_desc_ptr gdtr = { sizeof gdt - 1, (uint64_t)(uintptr_t)gdt };
    struct x64_desc_ptr idtr = { sizeof idt - 1, (uint64_t)(uintptr_t)idt };
    load_gdt(&gdtr);
    load_tss();
    load_idt(&idtr);
}

/*
 * Minimal ELF32 loader for the compatibility transition. The boot module is
 * treated as an immutable image, PT_LOAD pages are copied into private low
 * physical pages, then mapped user-accessible below 4 GiB.
 */
struct mb_module { uint32_t start, end, string, reserved; };
struct mb_info {
    uint32_t flags, mem_lower, mem_upper, boot_device, cmdline;
    uint32_t mods_count, mods_addr;
} __attribute__((packed));
struct compat_file {
    const char *path;
    const uint8_t *data;
    uint32_t len, path_len;
};
#define FD_NONE   0
#define FD_SERIAL 1
#define FD_FILE   2
#define FD_DIR    3
#define FD_PIPE_R 4
#define FD_PIPE_W 5
#define FD_NULL   6
#define FD_FB     7
#define FD_INPUT  8
#define FD_GPU    9
#define FD_OVERLAY 10
struct compat_fd_ent {
    int type;
    int idx;
    uint32_t off;
    char dir[256];
};
struct compat_pipe {
    int used;
    uint32_t rpos, wpos;
    uint8_t buf[16384];
};
static struct compat_file compat_files[320];
static uint32_t compat_nfiles;
static struct compat_fd_ent fds[16];
static struct compat_pipe pipes[4];
struct compat_overlay {
    int used, deleted;
    char path[256];
    uint32_t len;
    uint8_t data[65536];
};
static struct compat_overlay overlay[12];
struct compat_dir_overlay { int used; char path[256]; };
static struct compat_dir_overlay overlay_dirs[12];
static char compat_cwd[256] = "/";
static int compat_tty_raw;
static int compat_bundle;
static int proc_depth;
static uint64_t proc_saved_rsp[5];
static char proc_names[5][32];
static int proc_exit_code;
static int32_t last_child_pid;
static int32_t last_child_status;
static int32_t next_pid = 2;
static int input_timeout_ms;
static uint32_t mb_total_frames = 32768; /* default 128 MiB */
static uint32_t bundle_bytes;
static uint64_t boot_tsc;
static uint32_t syscall_count;

static inline uint64_t rdtsc64(void)
{
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}
static uint32_t compat_uptime_ms(void)
{
    if (!boot_tsc) boot_tsc = rdtsc64();
    return (uint32_t)((rdtsc64() - boot_tsc) / 1000000ull);
}

/* Parse the raw host-built K64B container while retaining pointers into the
 * immutable Multiboot module. */
static int compat_bundle_parse(const uint8_t *p, uint32_t len,
                               const uint8_t **elf, uint32_t *elf_len)
{
    if (len < 12 || p[0] != 'K' || p[1] != '6' || p[2] != '4' || p[3] != 'B')
        return -1;
    uint32_t esz = *(const uint32_t *)(p + 4);
    uint32_t count = *(const uint32_t *)(p + 8);
    if (esz > len - 12 || count > 320) return -1;
    uint32_t off = 12 + esz;
    compat_nfiles = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (off > len || len - off < 6) return -1;
        uint32_t plen = *(const uint16_t *)(p + off);
        uint32_t size = *(const uint32_t *)(p + off + 2);
        off += 6;
        if (!plen || plen > len - off) return -1;
        const char *path = (const char *)(p + off);
        off += plen;
        if (size > len - off) return -1;
        compat_files[i].path = path;
        compat_files[i].data = p + off;
        compat_files[i].len = size;
        compat_files[i].path_len = plen;
        compat_nfiles++;
        off += size;
    }
    for (int i = 0; i < 16; i++) fds[i].type = (i <= 2) ? FD_SERIAL : FD_NONE;
    for (int i = 0; i < 4; i++) pipes[i].used = 0;
    *elf = p + 12;
    *elf_len = esz;
    compat_bundle = 1;
    return 0;
}
static int path_eq(const char *a, const char *b, uint32_t blen)
{
    for (uint32_t i = 0; i < blen; i++) if (a[i] != b[i]) return 0;
    return a[blen] == 0;
}
static void compat_serial(uint8_t c)
{
    uint8_t ready;
    do __asm__ volatile ("inb %1,%0" : "=a"(ready) : "Nd"((uint16_t)0x3fd));
    while (!(ready & 0x20));
    __asm__ volatile ("outb %0,%1" :: "a"(c), "Nd"((uint16_t)0x3f8));
    x64_console_byte(c);
}
static int compat_serial_rx_ready(void)
{
    uint8_t lsr;
    __asm__ volatile ("inb %1,%0" : "=a"(lsr) : "Nd"((uint16_t)0x3fd));
    if (lsr & 1) return 1;
    return x64_kbd_ready();
}
static uint8_t compat_serial_rx(void)
{
    for (;;) {
        uint8_t lsr;
        __asm__ volatile ("inb %1,%0" : "=a"(lsr) : "Nd"((uint16_t)0x3fd));
        if (lsr & 1) {
            uint8_t ch;
            __asm__ volatile ("inb %1,%0" : "=a"(ch) : "Nd"((uint16_t)0x3f8));
            return ch;
        }
        if (x64_kbd_ready()) return x64_kbd_getc();
    }
}
static void compat_norm_path(const char *in, char *out, uint32_t max)
{
    char tmp[256];
    uint32_t pos = 0;
    if (!in || in[0] != '/') {
        for (uint32_t i = 0; compat_cwd[i] && pos + 1 < sizeof(tmp); i++)
            tmp[pos++] = compat_cwd[i];
        if (pos == 0 || tmp[pos - 1] != '/') {
            if (pos + 1 < sizeof(tmp)) tmp[pos++] = '/';
        }
    } else {
        tmp[pos++] = '/';
    }
    if (in) {
        const char *p = in;
        while (*p) {
            while (*p == '/') p++;
            if (!*p) break;
            const char *seg = p;
            uint32_t slen = 0;
            while (p[slen] && p[slen] != '/') slen++;
            p += slen;
            if (slen == 1 && seg[0] == '.') continue;
            if (slen == 2 && seg[0] == '.' && seg[1] == '.') {
                if (pos > 1) {
                    if (tmp[pos - 1] == '/') pos--;
                    while (pos > 1 && tmp[pos - 1] != '/') pos--;
                }
                continue;
            }
            if (pos > 1 && tmp[pos - 1] != '/' && pos + 1 < sizeof(tmp))
                tmp[pos++] = '/';
            for (uint32_t i = 0; i < slen && pos + 1 < sizeof(tmp); i++)
                tmp[pos++] = seg[i];
        }
    }
    if (pos == 0) tmp[pos++] = '/';
    if (pos > 1 && tmp[pos - 1] == '/') pos--;
    tmp[pos] = 0;
    for (uint32_t i = 0; i < max; i++) {
        out[i] = tmp[i];
        if (!tmp[i]) break;
    }
    if (max) out[max - 1] = 0;
}
static int compat_find_file(const char *norm);
static int overlay_find(const char *path)
{
    for (int i = 0; i < 12; i++) {
        if (!overlay[i].used) continue;
        uint32_t j = 0;
        while (path[j] == overlay[i].path[j] && path[j]) j++;
        if (!path[j] && !overlay[i].path[j]) return i;
    }
    return -1;
}
static int overlay_create(const char *path, int copy_bundle)
{
    int oi = overlay_find(path);
    if (oi >= 0) return oi;
    for (oi = 0; oi < 12 && overlay[oi].used; oi++);
    if (oi == 12) return -1;
    overlay[oi].used = 1; overlay[oi].deleted = 0; overlay[oi].len = 0;
    uint32_t j = 0;
    while (path[j] && j < sizeof(overlay[oi].path) - 1) {
        overlay[oi].path[j] = path[j]; j++;
    }
    overlay[oi].path[j] = 0;
    if (copy_bundle) {
        int fi = compat_find_file(path);
        if (fi >= 0) {
            uint32_t n = compat_files[fi].len;
            if (n > sizeof(overlay[oi].data)) n = sizeof(overlay[oi].data);
            for (uint32_t k = 0; k < n; k++) overlay[oi].data[k] = compat_files[fi].data[k];
            overlay[oi].len = n;
        }
    }
    return oi;
}
static int compat_find_file(const char *norm)
{
    for (uint32_t i = 0; i < compat_nfiles; i++) {
        if (path_eq(norm, compat_files[i].path, compat_files[i].path_len))
            return (int)i;
    }
    return -1;
}
static int compat_is_dir(const char *norm)
{
    if (norm[0] == '/' && norm[1] == 0) return 1;
    for (int i = 0; i < 12; i++) {
        if (!overlay_dirs[i].used) continue;
        uint32_t j = 0;
        while (norm[j] == overlay_dirs[i].path[j] && norm[j]) j++;
        if (!norm[j] && !overlay_dirs[i].path[j]) return 1;
    }
    uint32_t nlen = 0;
    while (norm[nlen]) nlen++;
    for (uint32_t i = 0; i < compat_nfiles; i++) {
        const char *fp = compat_files[i].path;
        if (compat_files[i].path_len > nlen && fp[nlen] == '/') {
            int match = 1;
            for (uint32_t j = 0; j < nlen; j++) {
                if (fp[j] != norm[j]) { match = 0; break; }
            }
            if (match) return 1;
        }
    }
    return 0;
}
struct compat_kstat {
    uint32_t ino, mode, size, csize, nlink, mtime;
};
struct compat_kdent {
    uint32_t d_ino, d_type, d_size, d_csize;
    char d_name[64];
};
static int compat_readdir_idx(const char *dir, uint32_t target_idx, struct compat_kdent *de)
{
    uint32_t dlen = 0;
    while (dir[dlen]) dlen++;
    int is_root = (dlen == 1 && dir[0] == '/');
    uint32_t seen_idx = 0;
    for (uint32_t i = 0; i < compat_nfiles; i++) {
        const char *fp = compat_files[i].path;
        if (is_root) {
            if (fp[0] != '/') continue;
        } else {
            if (compat_files[i].path_len <= dlen || fp[dlen] != '/') continue;
            int match = 1;
            for (uint32_t j = 0; j < dlen; j++) {
                if (fp[j] != dir[j]) { match = 0; break; }
            }
            if (!match) continue;
        }
        const char *fp_end = fp + compat_files[i].path_len;
        const char *rel = is_root ? fp + 1 : fp + dlen + 1;
        if (rel >= fp_end) continue;
        uint32_t nlen = 0;
        while (rel + nlen < fp_end && rel[nlen] != '/' && nlen < 63) nlen++;
        int is_sub = (rel + nlen < fp_end && rel[nlen] == '/');
        /* Deduplicate directory names against earlier entries */
        int dup = 0;
        for (uint32_t k = 0; k < i; k++) {
            const char *kp = compat_files[k].path;
            if (is_root) {
                if (kp[0] != '/') continue;
            } else {
                if (compat_files[k].path_len <= dlen || kp[dlen] != '/') continue;
                int m2 = 1;
                for (uint32_t j = 0; j < dlen; j++) {
                    if (kp[j] != dir[j]) { m2 = 0; break; }
                }
                if (!m2) continue;
            }
            const char *kp_end = kp + compat_files[k].path_len;
            const char *krel = is_root ? kp + 1 : kp + dlen + 1;
            uint32_t kn = 0;
            while (krel + kn < kp_end && krel[kn] != '/' && kn < 63) kn++;
            if (kn == nlen) {
                int eq = 1;
                for (uint32_t j = 0; j < nlen; j++) {
                    if (krel[j] != rel[j]) { eq = 0; break; }
                }
                if (eq) { dup = 1; break; }
            }
        }
        if (dup) continue;
        if (seen_idx == target_idx) {
            de->d_ino = i + 2;
            de->d_type = is_sub ? 4 : 8;
            de->d_size = is_sub ? 0 : compat_files[i].len;
            de->d_csize = de->d_size;
            for (uint32_t j = 0; j < nlen; j++) de->d_name[j] = rel[j];
            de->d_name[nlen] = 0;
            return 1;
        }
        seen_idx++;
    }
    return 0;
}
#define COMPAT_WINDOW_SIZE 0x00800000u
#define COMPAT_WINDOW_PTS  4u
#define MAX_PROC_DEPTH     4
static uint8_t proc_pages[MAX_PROC_DEPTH + 1][COMPAT_WINDOW_PTS * 512][4096] __attribute__((aligned(4096)));

struct compat_kzstat {
    uint32_t page_size, total_frames, free_frames, user_resident;
    uint32_t budget, proactive;
    uint32_t z_pages, z_slots, z_same, z_lz, z_lzh, z_raw, z_bytes;
    uint32_t z_dedup, z_pageouts, z_pageins;
    uint32_t fs_files, fs_bytes, fs_zbytes;
    uint32_t heap_total, heap_used;
};
struct compat_procinfo {
    int32_t pid, ppid, pgid, state;
    uint32_t resident, compressed, ticks;
    char name[32];
};
struct compat_sysinfo {
    uint32_t cr0, cr2, cr3, cr4, eflags;
    uint32_t gdt_base, gdt_limit, idt_base, idt_limit;
    uint32_t tss_esp0;
    uint32_t kernel_start, kernel_end, heap_start, heap_size;
    uint32_t total_frames, free_frames, max_frame;
    uint32_t ticks, hz, boot_epoch, nprocs, syscalls;
    char cmdline[128];
};
struct compat_memrange {
    uint64_t addr, len;
    uint32_t type, pad;
};
static uint32_t compat_used_frames(void)
{
    uint32_t user_pages = (uint32_t)(proc_depth + 1) * (COMPAT_WINDOW_PTS * 512u);
    uint32_t bundle_pages = (bundle_bytes + 4095u) / 4096u;
    uint32_t kern_pages = 512u + bundle_pages;
    uint32_t total = user_pages + kern_pages;
    return total < mb_total_frames ? total : mb_total_frames;
}
static void compat_fill_kzstat(struct compat_kzstat *z)
{
    uint32_t *p = (uint32_t *)z;
    for (uint32_t i = 0; i < sizeof(*z) / 4; i++) p[i] = 0;
    uint32_t used = compat_used_frames();
    uint32_t fs_b = 0;
    for (uint32_t i = 0; i < compat_nfiles; i++) fs_b += compat_files[i].len;
    z->page_size = 4096;
    z->total_frames = mb_total_frames;
    z->free_frames = mb_total_frames - used;
    z->user_resident = (uint32_t)(proc_depth + 1) * (COMPAT_WINDOW_PTS * 512u);
    z->fs_files = compat_nfiles;
    z->fs_bytes = fs_b;
    z->fs_zbytes = fs_b;
    z->heap_total = (MAX_PROC_DEPTH + 1) * COMPAT_WINDOW_SIZE;
    z->heap_used = used * 4096u;
}
static int32_t compat_kinfo(uint32_t what, uint32_t arg, uint32_t buf_va, uint32_t len)
{
    (void)arg;
    uint8_t *buf = (uint8_t *)(uintptr_t)buf_va;
    if (!buf || !len) return -22;
    if (what == 1) {
        if (len < sizeof(struct compat_sysinfo)) return -22;
        struct compat_sysinfo *si = (struct compat_sysinfo *)buf;
        uint32_t *p = (uint32_t *)si;
        for (uint32_t i = 0; i < sizeof(*si) / 4; i++) p[i] = 0;
        uint64_t cr0, cr2, cr3, cr4;
        __asm__ volatile ("mov %%cr0,%0" : "=r"(cr0));
        __asm__ volatile ("mov %%cr2,%0" : "=r"(cr2));
        __asm__ volatile ("mov %%cr3,%0" : "=r"(cr3));
        __asm__ volatile ("mov %%cr4,%0" : "=r"(cr4));
        si->cr0 = (uint32_t)cr0; si->cr2 = (uint32_t)cr2;
        si->cr3 = (uint32_t)cr3; si->cr4 = (uint32_t)cr4;
        si->eflags = 0x202;
        si->gdt_base = (uint32_t)(uintptr_t)gdt; si->gdt_limit = sizeof(gdt) - 1;
        si->idt_base = (uint32_t)(uintptr_t)idt; si->idt_limit = sizeof(idt) - 1;
        si->tss_esp0 = (uint32_t)tss.rsp0;
        si->kernel_start = 0x00100000u;
        si->kernel_end = 0x00200000u;
        si->heap_start = (uint32_t)(uintptr_t)proc_pages;
        si->heap_size = sizeof(proc_pages);
        si->total_frames = mb_total_frames;
        si->free_frames = mb_total_frames - compat_used_frames();
        si->max_frame = mb_total_frames;
        si->ticks = compat_uptime_ms();
        si->hz = 1000;
        si->nprocs = (uint32_t)(proc_depth + 1);
        si->syscalls = syscall_count;
        const char *cmd = "kiwi64 compat";
        for (int i = 0; cmd[i] && i < 127; i++) si->cmdline[i] = cmd[i];
        return (int32_t)sizeof(*si);
    }
    if (what == 2) {
        uint32_t n = len < sizeof(gdt) ? len : (uint32_t)sizeof(gdt);
        const uint8_t *src = (const uint8_t *)gdt;
        for (uint32_t i = 0; i < n; i++) buf[i] = src[i];
        return (int32_t)n;
    }
    if (what == 5) {
        if (len < sizeof(struct compat_memrange) * 2) return -22;
        struct compat_memrange *mr = (struct compat_memrange *)buf;
        mr[0].addr = 0; mr[0].len = 640 * 1024; mr[0].type = 1; mr[0].pad = 0;
        mr[1].addr = 0x100000ull; mr[1].len = (uint64_t)(mb_total_frames - 256) * 4096ull; mr[1].type = 1; mr[1].pad = 0;
        return (int32_t)(sizeof(struct compat_memrange) * 2);
    }
    if (what == 7) {
        const char *msg = "KIWI X86 64 KERNEL: LONG MODE ACTIVE\nCOMPAT MODE: KJS + KBASH READY\n";
        uint32_t i = 0;
        while (msg[i] && i < len) { buf[i] = (uint8_t)msg[i]; i++; }
        return (int32_t)i;
    }
    if (what == 11) {
        uint32_t n = len < 4096u ? len : 4096u;
        for (uint32_t i = 0; i < n; i++) buf[i] = x64_vga_font[i];
        return (int32_t)n;
    }
    return -38;
}

#define MMAP_ANON_VA 0x80000000u
#define MMAP_FB_VA   0x90000000u
#define MMAP_PTS     4u
static uint64_t mmap_pd[512] __attribute__((aligned(4096)));
static uint64_t mmap_anon_pt[MMAP_PTS][512] __attribute__((aligned(4096)));
static uint64_t mmap_fb_pt[MMAP_PTS][512] __attribute__((aligned(4096)));
static uint8_t mmap_pool[MMAP_PTS * 512][4096] __attribute__((aligned(4096)));
static uint8_t mmap_used[MMAP_PTS * 512];
static int mmap_inited;

struct compat_mmap_args {
    uint32_t addr, len;
    int32_t prot, flags, fd;
    uint32_t off;
};
struct compat_fb_mode { uint32_t width, height, bpp; };
struct compat_fb_info {
    uint32_t width, height, bpp, pitch, size, phys, vram;
    int32_t graphics;
    uint32_t bga_version;
};

static void ensure_mmap_tables(void)
{
    if (mmap_inited) return;
    mmap_inited = 1;
    x64_pml4[0] |= 0x004;
    x64_pdpt[2] = ((uint64_t)(uintptr_t)mmap_pd & ~0xfffull) | 0x007;
    for (uint32_t p = 0; p < MMAP_PTS; p++) {
        mmap_pd[p] = ((uint64_t)(uintptr_t)mmap_anon_pt[p] & ~0xfffull) | 0x007;
        mmap_pd[128u + p] = ((uint64_t)(uintptr_t)mmap_fb_pt[p] & ~0xfffull) | 0x007;
        for (uint32_t i = 0; i < 512; i++) {
            uint32_t pg = p * 512u + i;
            mmap_anon_pt[p][i] = ((uint64_t)(uintptr_t)mmap_pool[pg] & ~0xfffull) | 0x007;
            mmap_fb_pt[p][i] = (0xfd000000ull + (uint64_t)pg * 4096ull) | 0x007;
        }
    }
    uint64_t cr3;
    __asm__ volatile ("mov %%cr3,%0" : "=r"(cr3));
    __asm__ volatile ("mov %0,%%cr3" :: "r"(cr3) : "memory");
}

static int32_t compat_mmap_syscall(uint32_t arg_va)
{
    const struct compat_mmap_args *m = (const struct compat_mmap_args *)(uintptr_t)arg_va;
    if (!m || !m->len) return -22;
    ensure_mmap_tables();
    if (m->fd >= 0 && m->fd < 16 && fds[m->fd].type == FD_FB)
        return (int32_t)MMAP_FB_VA;
    uint32_t npages = (m->len + 4095u) >> 12;
    uint32_t total = MMAP_PTS * 512u;
    uint32_t run = 0, start = 0;
    for (uint32_t i = 0; i < total; i++) {
        if (!mmap_used[i]) {
            if (run == 0) start = i;
            run++;
            if (run == npages) {
                for (uint32_t k = 0; k < npages; k++) {
                    mmap_used[start + k] = 1;
                    uint64_t *q = (uint64_t *)mmap_pool[start + k];
                    for (int w = 0; w < 512; w++) q[w] = 0;
                }
                return (int32_t)(MMAP_ANON_VA + start * 4096u);
            }
        } else {
            run = 0;
        }
    }
    return -12;
}

static int32_t compat_munmap_syscall(uint32_t addr, uint32_t len)
{
    if (addr >= MMAP_ANON_VA && addr < MMAP_ANON_VA + MMAP_PTS * 512u * 4096u) {
        uint32_t start = (addr - MMAP_ANON_VA) >> 12;
        uint32_t npages = (len + 4095u) >> 12;
        for (uint32_t k = 0; k < npages && start + k < MMAP_PTS * 512u; k++)
            mmap_used[start + k] = 0;
    }
    return 0;
}
static int compat_spawn_syscall(uint32_t sp_va);
/* Kiwi i386 int 0x80 calls used by KJS file/module loading and kbash. */
int32_t x64_compat_syscall(uint32_t n, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    syscall_count++;
    if (n == 1) {
        if (proc_depth > 0) {
            proc_exit_code = (int)a;
            x64_leave_compat_child(proc_saved_rsp[proc_depth]);
        }
        compat_serial('E');
        __asm__ volatile ("cli");
        for (;;) __asm__ volatile ("hlt");
    }
    if (n == 4) {
        if (a >= 16) return -9;
        const uint8_t *src = (const uint8_t *)(uintptr_t)b;
        if (fds[a].type == FD_SERIAL) {
            for (uint32_t i = 0; i < c; i++) compat_serial(src[i]);
            return (int32_t)c;
        }
        if (fds[a].type == FD_PIPE_W) {
            struct compat_pipe *pp = &pipes[fds[a].idx];
            uint32_t w = 0;
            while (w < c && pp->wpos < sizeof(pp->buf)) pp->buf[pp->wpos++] = src[w++];
            return (int32_t)w;
        }
        if (fds[a].type == FD_OVERLAY) {
            struct compat_overlay *o = &overlay[fds[a].idx];
            if (fds[a].off >= sizeof(o->data)) return -27;
            uint32_t nwrite = c;
            if (nwrite > sizeof(o->data) - fds[a].off)
                nwrite = sizeof(o->data) - fds[a].off;
            for (uint32_t i = 0; i < nwrite; i++) o->data[fds[a].off + i] = src[i];
            fds[a].off += nwrite;
            if (fds[a].off > o->len) o->len = fds[a].off;
            return (int32_t)nwrite;
        }
        if (fds[a].type == FD_NULL) return (int32_t)c;
        return -9;
    }
    if (n == 7) {
        if (last_child_pid != 0 && ((int32_t)a == -1 || (int32_t)a == last_child_pid)) {
            int32_t pid = last_child_pid;
            if (b) *(int32_t *)(uintptr_t)b = last_child_status;
            last_child_pid = 0;
            return pid;
        }
        if (c & 1) return 0;
        return -10;
    }
    if (n == 9) return proc_depth + 1;
    if (n == 31) return proc_depth;
    if (n == 33) return 0;
    if (n == 19) return (int32_t)compat_uptime_ms();
    if (n == 23) {
        uint32_t end = compat_uptime_ms() + a;
        while (compat_uptime_ms() < end) __asm__ volatile ("pause");
        return 0;
    }
    if (n == 30) return 0;
    if (n == 21) {
        if (!a) return -14;
        compat_fill_kzstat((struct compat_kzstat *)(uintptr_t)a);
        return 0;
    }
    if (n == 22) return 0;
    if (n == 28) {
        if (!a || (int32_t)b <= 0) return -22;
        struct compat_procinfo *pi = (struct compat_procinfo *)(uintptr_t)a;
        int cnt = proc_depth + 1;
        if (cnt > (int)b) cnt = (int)b;
        for (int i = 0; i < cnt; i++) {
            pi[i].pid = i + 1;
            pi[i].ppid = i;
            pi[i].pgid = i + 1;
            pi[i].state = (i == proc_depth) ? 1 : 2;
            pi[i].resident = COMPAT_WINDOW_PTS * 512u;
            pi[i].compressed = 0;
            pi[i].ticks = compat_uptime_ms();
            int j = 0;
            while (proc_names[i][j] && j < 31) { pi[i].name[j] = proc_names[i][j]; j++; }
            while (j < 32) pi[i].name[j++] = 0;
        }
        return cnt;
    }
    if (n == 37) return compat_mmap_syscall(a);
    if (n == 38) return compat_munmap_syscall(a, b);
    if (n == 41) return compat_kinfo(a, b, c, d);
    if (n == 43) { x64_sod64_panic(43, a, 0); return 0; }
    if (n == 10) {
        uint32_t old = x64_compat_brk, next = old + a;
        if (next < x64_compat_brk_floor || next > x64_compat_brk_limit || next < old)
            return -12;
        x64_compat_brk = next;
        return (int32_t)old;
    }
    if (n == 20) {
        if (a >= 16) return -9;
        /* FIONBIO is per-fd state on i386; polling compat pipes are already
         * nonblocking, so accept the same request for terminal clients. */
        if (b == 0x5421u) return 0;
        if (fds[a].type == FD_FB) {
            if (b == 0x4600 && c) {
                struct compat_fb_info *fi = (struct compat_fb_info *)(uintptr_t)c;
                fi->width = x64_fb_width();
                fi->height = x64_fb_height();
                fi->bpp = 32;
                fi->pitch = fi->width * 4u;
                fi->size = fi->pitch * fi->height;
                fi->phys = 0xfd000000u;
                fi->vram = 16u * 1024u * 1024u;
                fi->graphics = x64_fb_is_gfx();
                fi->bga_version = 0xB0C5u;
                return 0;
            }
            if (b == 0x4601 && c) {
                const struct compat_fb_mode *m = (const struct compat_fb_mode *)(uintptr_t)c;
                return x64_fb_set_mode(m->width, m->height, m->bpp);
            }
            if (b == 0x4602) { x64_fb_text_mode(); return 0; }
            return -22;
        }
        if (fds[a].type == FD_INPUT) {
            if (b == 0x6900) { input_timeout_ms = (int32_t)c; return 0; }
            return -22;
        }
        if (fds[a].type == FD_GPU) return x64_gpu_ioctl(b, c);
        if (fds[a].type != FD_SERIAL) return -25;
        if (b == 1) { compat_tty_raw = (int)c; return 0; }
        if (b == 2) return compat_tty_raw;
        if (b == 3) return 0;
        if (b == 4) return (29 << 16) | 64;
        if (b == 5) return 1;
        return -25;
    }
    if (n == 24) {
        char *u = (char *)(uintptr_t)a;
        const char *vals[5] = { "Kiwi", "kiwi64", "0.1", "x86_64-compat", "x86_64" };
        const int lens[5] = { 32, 32, 32, 64, 32 };
        int off = 0;
        for (int f = 0; f < 5; f++) {
            char *dst = u + off;
            int i = 0;
            while (vals[f][i] && i + 1 < lens[f]) { dst[i] = vals[f][i]; i++; }
            while (i < lens[f]) dst[i++] = 0;
            off += lens[f];
        }
        return 0;
    }
    if (n == 27) {
        int *pfds = (int *)(uintptr_t)a;
        int pidx = -1;
        for (int i = 0; i < 4; i++) if (!pipes[i].used) { pidx = i; break; }
        if (pidx < 0) return -24;
        int rfd = -1, wfd = -1;
        for (int fd = 3; fd < 16; fd++) {
            if (fds[fd].type == FD_NONE) {
                if (rfd < 0) rfd = fd;
                else { wfd = fd; break; }
            }
        }
        if (rfd < 0 || wfd < 0) return -24;
        pipes[pidx].used = 1; pipes[pidx].rpos = 0; pipes[pidx].wpos = 0;
        fds[rfd].type = FD_PIPE_R; fds[rfd].idx = pidx;
        fds[wfd].type = FD_PIPE_W; fds[wfd].idx = pidx;
        pfds[0] = rfd; pfds[1] = wfd;
        return 0;
    }
    if (n == 26) {
        if (a >= 16 || b >= 16 || fds[a].type == FD_NONE) return -9;
        fds[b] = fds[a];
        return (int32_t)b;
    }
    if (n == 34) {
        if (a >= 16 || fds[a].type == FD_NONE) return -9;
        for (int fd = 3; fd < 16; fd++) {
            if (fds[fd].type == FD_NONE) { fds[fd] = fds[a]; return fd; }
        }
        return -24;
    }
    if (n == 3 && a < 16) {
        if (fds[a].type == FD_SERIAL) {
            if (c == 0) return 0;
            uint8_t *dst = (uint8_t *)(uintptr_t)b;
            uint32_t got = 0;
            while (got < c) {
                if (got > 0 && !compat_serial_rx_ready()) break;
                uint8_t ch = compat_serial_rx();
                if (!compat_tty_raw) {
                    if (ch == '\r') ch = '\n';
                    compat_serial(ch);
                }
                dst[got++] = ch;
                if (!compat_tty_raw && ch == '\n') break;
            }
            return (int32_t)got;
        }
        if (fds[a].type == FD_PIPE_R) {
            struct compat_pipe *pp = &pipes[fds[a].idx];
            uint32_t avail = pp->wpos - pp->rpos;
            uint32_t count = c < avail ? c : avail;
            uint8_t *dst = (uint8_t *)(uintptr_t)b;
            for (uint32_t i = 0; i < count; i++) dst[i] = pp->buf[pp->rpos + i];
            pp->rpos += count;
            return (int32_t)count;
        }
        if (fds[a].type == FD_NULL) return 0;
        if (fds[a].type == FD_INPUT) {
            if (c < 28) return -22;
            return x64_input_poll((void *)(uintptr_t)b, input_timeout_ms) ? 28 : 0;
        }
    }
    if (!compat_bundle) return -38;
    if (n == 32) return compat_spawn_syscall(a);
    if (n == 18) {
        char *dst = (char *)(uintptr_t)a;
        uint32_t len = 0;
        while (compat_cwd[len]) len++;
        if (b < len + 1) return -34;
        for (uint32_t i = 0; i <= len; i++) dst[i] = compat_cwd[i];
        return (int32_t)len;
    }
    if (n == 17) {
        char norm[256];
        compat_norm_path((const char *)(uintptr_t)a, norm, sizeof(norm));
        if (!compat_is_dir(norm)) return -2;
        for (uint32_t i = 0; i < sizeof(compat_cwd); i++) {
            compat_cwd[i] = norm[i];
            if (!norm[i]) break;
        }
        return 0;
    }
    if (n == 15) { /* mkdir: create an ephemeral compatibility directory */
        char norm[256];
        compat_norm_path((const char *)(uintptr_t)a, norm, sizeof(norm));
        if (compat_is_dir(norm) || compat_find_file(norm) >= 0) return -17;
        for (int i = 0; i < 12; i++) if (!overlay_dirs[i].used) {
            overlay_dirs[i].used = 1;
            uint32_t j = 0; while (norm[j] && j < 255) { overlay_dirs[i].path[j] = norm[j]; j++; }
            overlay_dirs[i].path[j] = 0;
            return 0;
        }
        return -28;
    }
    if (n == 16) { /* unlink/rm: hide a bundled file or remove an overlay */
        char norm[256];
        compat_norm_path((const char *)(uintptr_t)a, norm, sizeof(norm));
        int oi = overlay_find(norm);
        if (oi < 0) oi = overlay_create(norm, 0);
        if (oi < 0) return -28;
        overlay[oi].deleted = 1;
        overlay[oi].len = 0;
        return 0;
    }
    if (n == 5) {
        char norm[256];
        compat_norm_path((const char *)(uintptr_t)a, norm, sizeof(norm));
        if (path_eq(norm, "/dev/null", 9) || path_eq(norm, "/dev/fb0", 8) ||
            path_eq(norm, "/dev/input", 10) || path_eq(norm, "/dev/gpu0", 9)) {
            for (int fd = 3; fd < 16; fd++) {
                if (fds[fd].type == FD_NONE) {
                    if (path_eq(norm, "/dev/null", 9)) fds[fd].type = FD_NULL;
                    else if (path_eq(norm, "/dev/fb0", 8)) fds[fd].type = FD_FB;
                    else if (path_eq(norm, "/dev/gpu0", 9)) fds[fd].type = FD_GPU;
                    else { fds[fd].type = FD_INPUT; input_timeout_ms = 0; x64_input_open(); }
                    return fd;
                }
            }
            return -24;
        }
        int writable = (b & 3u) != 0 || (b & (0x40u | 0x200u | 0x400u));
        int oidx = overlay_find(norm);
        if (oidx >= 0 && overlay[oidx].deleted) return -2;
        int is_dir = compat_is_dir(norm);
        int fidx = is_dir ? -1 : compat_find_file(norm);
        if (writable && !is_dir) {
            if (oidx < 0) oidx = overlay_create(norm, fidx >= 0);
            if (oidx < 0) return -28;
            if (b & 0x200u) overlay[oidx].len = 0;
        } else if (!is_dir && fidx < 0 && oidx < 0) return -2;
        if ((b & 0x10000u) && !is_dir) return -20;
        for (int fd = 3; fd < 16; fd++) {
            if (fds[fd].type == FD_NONE) {
                if (is_dir) {
                    fds[fd].type = FD_DIR;
                    fds[fd].off = 0;
                    for (uint32_t i = 0; i < 256; i++) {
                        fds[fd].dir[i] = norm[i];
                        if (!norm[i]) break;
                    }
                } else if (oidx >= 0) {
                    fds[fd].type = FD_OVERLAY;
                    fds[fd].idx = oidx;
                    fds[fd].off = (b & 0x400u) ? overlay[oidx].len : 0;
                } else {
                    fds[fd].type = FD_FILE;
                    fds[fd].idx = fidx;
                    fds[fd].off = 0;
                }
                return fd;
            }
        }
        return -24;
    }
    if (n == 6) {
        if (a >= 16 || fds[a].type == FD_NONE) return -9;
        if (fds[a].type == FD_FB && x64_fb_is_gfx()) x64_fb_text_mode();
        if (fds[a].type == FD_PIPE_R || fds[a].type == FD_PIPE_W) {
            int pidx = fds[a].idx;
            fds[a].type = FD_NONE;
            int still = 0;
            for (int i = 0; i < 16; i++)
                if ((fds[i].type == FD_PIPE_R || fds[i].type == FD_PIPE_W) && fds[i].idx == pidx) still = 1;
            if (!still) pipes[pidx].used = 0;
            return 0;
        }
        fds[a].type = FD_NONE; return 0;
    }
    if (n == 3) {
        if (a >= 16) return -9;
        if (fds[a].type == FD_OVERLAY) {
            struct compat_overlay *o = &overlay[fds[a].idx];
            uint32_t count = c, left = o->len - fds[a].off;
            if (count > left) count = left;
            uint8_t *dst = (uint8_t *)(uintptr_t)b;
            for (uint32_t i = 0; i < count; i++) dst[i] = o->data[fds[a].off + i];
            fds[a].off += count;
            return (int32_t)count;
        }
        if (fds[a].type != FD_FILE) return -9;
        struct compat_file *f = &compat_files[fds[a].idx];
        uint32_t count = c, left = f->len - fds[a].off;
        if (count > left) count = left;
        uint8_t *dst = (uint8_t *)(uintptr_t)b;
        for (uint32_t i = 0; i < count; i++) dst[i] = f->data[fds[a].off + i];
        fds[a].off += count;
        return (int32_t)count;
    }
    if (n == 11) {
        if (a >= 16 || (fds[a].type != FD_FILE && fds[a].type != FD_OVERLAY)) return -9;
        uint32_t end = fds[a].type == FD_OVERLAY ? overlay[fds[a].idx].len : compat_files[fds[a].idx].len;
        uint32_t pos = c == 0 ? b : c == 1 ? fds[a].off + b : end + b;
        if (pos > end) return -22;
        fds[a].off = pos; return (int32_t)pos;
    }
    if (n == 12) {
        char norm[256];
        compat_norm_path((const char *)(uintptr_t)a, norm, sizeof(norm));
        struct compat_kstat *st = (struct compat_kstat *)(uintptr_t)b;
        if (compat_is_dir(norm)) {
            st->ino = 1; st->mode = 0040755; st->size = 0; st->csize = 0; st->nlink = 1; st->mtime = 0;
            return 0;
        }
        int fidx = compat_find_file(norm);
        if (fidx < 0) return -2;
        st->ino = (uint32_t)fidx + 2;
        st->mode = 0100644;
        st->size = compat_files[fidx].len;
        st->csize = st->size;
        st->nlink = 1;
        st->mtime = 0;
        return 0;
    }
    if (n == 13) {
        struct compat_kstat *st = (struct compat_kstat *)(uintptr_t)b;
        if (a >= 16 || fds[a].type == FD_NONE) return -9;
        if (fds[a].type == FD_SERIAL || fds[a].type == FD_PIPE_R || fds[a].type == FD_PIPE_W) {
            st->ino = a + 1; st->mode = 0020666; st->size = 0; st->csize = 0; st->nlink = 1; st->mtime = 0;
            return 0;
        }
        if (fds[a].type == FD_DIR) {
            st->ino = 1; st->mode = 0040755; st->size = 0; st->csize = 0; st->nlink = 1; st->mtime = 0;
            return 0;
        }
        st->ino = (uint32_t)fds[a].idx + 2;
        st->mode = 0100644;
        st->size = compat_files[fds[a].idx].len;
        st->csize = st->size;
        st->nlink = 1;
        st->mtime = 0;
        return 0;
    }
    if (n == 14) {
        if (a >= 16 || fds[a].type != FD_DIR) return -9;
        return compat_readdir_idx(fds[a].dir, b, (struct compat_kdent *)(uintptr_t)c);
    }
    return -38;
}

struct elf32_hdr {
    uint8_t ident[16]; uint16_t type, machine; uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} __attribute__((packed));
struct elf32_phdr {
    uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align;
} __attribute__((packed));

/* An 8 MiB compatibility user window. The static KJS image itself is
 * approximately 1 MiB; the remaining space provides its libc/QuickJS heap
 * and a guarded top page for the initial stack. */
static uint64_t loader_pd[512] __attribute__((aligned(4096)));
static uint64_t loader_pt[COMPAT_WINDOW_PTS][512] __attribute__((aligned(4096)));
static uint32_t loader_window;
static int current_slot;
uint32_t x64_compat_brk;
uint32_t x64_compat_brk_floor;
uint32_t x64_compat_brk_limit;

static inline void invlpg64(uint64_t address)
{
    __asm__ volatile ("invlpg (%0)" :: "r"(address) : "memory");
}
static void switch_proc_pages(int slot)
{
    current_slot = slot;
    for (uint32_t p = 0; p < COMPAT_WINDOW_PTS; p++) {
        for (uint32_t i = 0; i < 512; i++) {
            uint32_t page = p * 512 + i;
            loader_pt[p][i] = ((uint64_t)(uintptr_t)proc_pages[slot][page] & ~0xfffull) | 0x007;
            invlpg64(loader_window + page * 4096u);
        }
    }
}
static int map_user_window(uint32_t va)
{
    uint32_t window = va & ~(COMPAT_WINDOW_SIZE - 1);
    uint32_t pdpt_index = va >> 30;
    uint32_t pd_index = (va >> 21) & 511;
    if ((loader_window && loader_window != window) || pd_index + COMPAT_WINDOW_PTS > 512)
        return -1;
    if (loader_window == window)
        return 0;               /* PT_LOAD copy calls this once per byte. */
    loader_window = window;
    x64_pml4[0] |= 0x004;
    if (pdpt_index == 0)
        x64_pdpt[0] |= 0x004;
    else
        x64_pdpt[pdpt_index] = ((uint64_t)(uintptr_t)loader_pd & ~0xfffull) | 0x007;
    for (uint32_t p = 0; p < COMPAT_WINDOW_PTS; p++) {
        uint64_t *pd = pdpt_index == 0 ? x64_pd : loader_pd;
        pd[pd_index + p] = ((uint64_t)(uintptr_t)loader_pt[p] & ~0xfffull) | 0x007;
    }
    switch_proc_pages(current_slot);
    return 0;
}
static uint8_t *map_user_page(uint32_t va)
{
    if (map_user_window(va) < 0)
        return 0;
    return proc_pages[current_slot][(va - loader_window) >> 12];
}
static int elf32_load_proc(const uint8_t *file, uint32_t len, uint32_t *entry, uint32_t *stack,
                           int argc, const char **argv, int slot)
{
    if (len < sizeof(struct elf32_hdr)) return -1;
    const struct elf32_hdr *h = (const struct elf32_hdr *)file;
    if (h->ident[0] != 0x7f || h->ident[1] != 'E' || h->ident[2] != 'L' ||
        h->ident[3] != 'F' || h->ident[4] != 1 || h->machine != 3 ||
        h->phentsize != sizeof(struct elf32_phdr) || h->phoff > len ||
        h->phnum > (len - h->phoff) / sizeof(struct elf32_phdr))
        return -1;
    current_slot = slot;
    for (uint32_t pg = 0; pg < COMPAT_WINDOW_PTS * 512; pg++) {
        uint64_t *q = (uint64_t *)proc_pages[slot][pg];
        for (int k = 0; k < 512; k++) q[k] = 0;
    }
    loader_window = 0;
    uint32_t image_end = 0;
    for (uint16_t n = 0; n < h->phnum; n++) {
        const struct elf32_phdr *p = (const struct elf32_phdr *)(file + h->phoff) + n;
        if (p->type != 1) continue;
        if (p->filesz > p->memsz || p->offset > len || p->filesz > len - p->offset) return -1;
        if (p->vaddr < 0x08000000u || p->vaddr + p->memsz < p->vaddr) return -1;
        if (!map_user_page(p->vaddr) || !map_user_page(p->vaddr + p->memsz - 1))
            return -1;
        for (uint32_t i = 0; i < p->memsz; i++) {
            uint8_t *page = map_user_page(p->vaddr + i);
            if (!page) return -1;
            if (i < p->filesz) page[(p->vaddr + i) & 4095] = file[p->offset + i];
        }
        if (p->vaddr + p->memsz > image_end)
            image_end = p->vaddr + p->memsz;
    }
    if (!loader_window || h->entry < loader_window || h->entry >= loader_window + COMPAT_WINDOW_SIZE)
        return -1;
    x64_compat_brk_floor = (image_end + 4095u) & ~4095u;
    x64_compat_brk = x64_compat_brk_floor;
    x64_compat_brk_limit = loader_window + COMPAT_WINDOW_SIZE - 0x4000u;
    {
        uint32_t str_ptr = loader_window + COMPAT_WINDOW_SIZE - 0x2000u;
        uint32_t *initial = (uint32_t *)(uintptr_t)(loader_window + COMPAT_WINDOW_SIZE - 0x2800u);
        if (argc > 24) argc = 24;
        initial[0] = (uint32_t)argc;
        initial[1] = (uint32_t)(uintptr_t)&initial[4];
        initial[2] = (uint32_t)(uintptr_t)&initial[4 + argc + 1];
        initial[3] = 0;
        for (int a = 0; a < argc; a++) {
            initial[4 + a] = str_ptr;
            const char *s = argv[a];
            for (uint32_t j = 0; j < 255; j++) {
                *(uint8_t *)(uintptr_t)(str_ptr++) = (uint8_t)s[j];
                if (!s[j]) break;
            }
        }
        initial[4 + argc] = 0;
        initial[4 + argc + 1] = 0;
        *stack = (uint32_t)(uintptr_t)initial;
    }
    if (slot == 0) {
        uint32_t original_entry = h->entry;
        uint32_t trampoline = loader_window + COMPAT_WINDOW_SIZE - 0x3000u;
        uint32_t message = loader_window + COMPAT_WINDOW_SIZE - 0x1e00u;
        static const char text[] = "KJS: compat process entered\n";
        uint8_t *p = (uint8_t *)(uintptr_t)trampoline;
        for (uint32_t i = 0; i < sizeof text; i++)
            *(uint8_t *)(uintptr_t)(message + i) = (uint8_t)text[i];
        uint8_t code[] = { 0xb8,4,0,0,0, 0xbb,1,0,0,0, 0xb9,0,0,0,0,
                           0xba,(uint8_t)(sizeof text - 1),0,0,0, 0xcd,0x80,
                           0xb8,0,0,0,0, 0xff,0xe0 };
        code[11] = (uint8_t)message; code[12] = (uint8_t)(message >> 8);
        code[13] = (uint8_t)(message >> 16); code[14] = (uint8_t)(message >> 24);
        code[23] = (uint8_t)original_entry; code[24] = (uint8_t)(original_entry >> 8);
        code[25] = (uint8_t)(original_entry >> 16); code[26] = (uint8_t)(original_entry >> 24);
        for (uint32_t i = 0; i < sizeof code; i++) p[i] = code[i];
        *entry = trampoline;
    } else {
        *entry = h->entry;
    }
    return 0;
}
struct compat_spawn_args {
    uint32_t path, argv;
    int32_t fd_in, fd_out, fd_err, pgid;
};
static int compat_spawn_syscall(uint32_t sp_va)
{
    if (proc_depth >= MAX_PROC_DEPTH) return -12;
    const struct compat_spawn_args *sp = (const struct compat_spawn_args *)(uintptr_t)sp_va;
    if (!sp || !sp->path) return -14;
    char norm[256];
    compat_norm_path((const char *)(uintptr_t)sp->path, norm, sizeof(norm));
    int fidx = compat_find_file(norm);
    if (fidx < 0) return -2;

    char arg_buf[18][128];
    const char *c_argv[18];
    int argc = 0;
    if (sp->argv) {
        const uint32_t *uargv = (const uint32_t *)(uintptr_t)sp->argv;
        while (argc < 16 && uargv[argc]) {
            const char *s = (const char *)(uintptr_t)uargv[argc];
            int i = 0;
            while (s[i] && i < 127) { arg_buf[argc + 2][i] = s[i]; i++; }
            arg_buf[argc + 2][i] = 0;
            argc++;
        }
    }
    const uint8_t *elf = compat_files[fidx].data;
    uint32_t elf_len = compat_files[fidx].len;
    int final_argc = 0;
    if (elf_len >= 2 && elf[0] == '#' && elf[1] == '!') {
        uint32_t p = 2;
        while (p < elf_len && (elf[p] == ' ' || elf[p] == '\t')) p++;
        int ii = 0;
        while (p < elf_len && elf[p] != '\n' && elf[p] != '\r' && elf[p] != ' ' && ii < 127)
            arg_buf[0][ii++] = (char)elf[p++];
        arg_buf[0][ii] = 0;
        int iidx = compat_find_file(arg_buf[0]);
        if (iidx < 0) return -2;
        elf = compat_files[iidx].data;
        elf_len = compat_files[iidx].len;
        c_argv[final_argc++] = arg_buf[0];
        c_argv[final_argc++] = norm;
        for (int a = 1; a < argc; a++) c_argv[final_argc++] = arg_buf[a + 2];
    } else if (elf_len >= 4 && elf[0] == 0x7f && elf[1] == 'E' && elf[2] == 'L' && elf[3] == 'F') {
        for (int a = 0; a < argc; a++) c_argv[final_argc++] = arg_buf[a + 2];
        if (final_argc == 0) c_argv[final_argc++] = norm;
    } else {
        /* Plain .js file or script without shebang: run via /bin/kjs */
        int kidx = compat_find_file("/bin/kjs");
        if (kidx < 0) return -8;
        elf = compat_files[kidx].data;
        elf_len = compat_files[kidx].len;
        c_argv[final_argc++] = "/bin/kjs";
        c_argv[final_argc++] = norm;
        for (int a = 1; a < argc; a++) c_argv[final_argc++] = arg_buf[a + 2];
    }

    uint32_t saved_brk = x64_compat_brk;
    uint32_t saved_brk_floor = x64_compat_brk_floor;
    uint32_t saved_brk_limit = x64_compat_brk_limit;
    uint64_t saved_rsp0 = tss.rsp0;
    int saved_tty_raw = compat_tty_raw;
    struct compat_fd_ent saved_fds[16];
    for (int i = 0; i < 16; i++) saved_fds[i] = fds[i];

    if (sp->fd_in >= 0 && sp->fd_in < 16) fds[0] = saved_fds[sp->fd_in];
    if (sp->fd_out >= 0 && sp->fd_out < 16) fds[1] = saved_fds[sp->fd_out];
    if (sp->fd_err >= 0 && sp->fd_err < 16) fds[2] = saved_fds[sp->fd_err];

    proc_depth++;
    {
        const char *bn = norm;
        for (const char *q = norm; *q; q++) if (*q == '/') bn = q + 1;
        int j = 0;
        while (bn[j] && j < 31) { proc_names[proc_depth][j] = bn[j]; j++; }
        proc_names[proc_depth][j] = 0;
    }
    uint32_t entry, stack;
    if (elf32_load_proc(elf, elf_len, &entry, &stack, final_argc, c_argv, proc_depth) < 0) {
        proc_depth--;
        switch_proc_pages(proc_depth);
        x64_compat_brk = saved_brk;
        x64_compat_brk_floor = saved_brk_floor;
        x64_compat_brk_limit = saved_brk_limit;
        tss.rsp0 = saved_rsp0;
        compat_tty_raw = saved_tty_raw;
        for (int i = 0; i < 16; i++) fds[i] = saved_fds[i];
        return -8;
    }
    x64_run_compat_child(entry, stack, &proc_saved_rsp[proc_depth], &tss.rsp0);

    proc_depth--;
    switch_proc_pages(proc_depth);
    x64_compat_brk = saved_brk;
    x64_compat_brk_floor = saved_brk_floor;
    x64_compat_brk_limit = saved_brk_limit;
    tss.rsp0 = saved_rsp0;
    compat_tty_raw = saved_tty_raw;
    for (int i = 0; i < 16; i++) fds[i] = saved_fds[i];

    last_child_pid = next_pid++;
    last_child_status = (proc_exit_code & 0xff) << 8;
    return last_child_pid;
}
/* Return 1 only when a Multiboot module was accepted and entered. */
int x64_compat_elf_start(uint32_t mbi_addr)
{
    const struct mb_info *mb = (const struct mb_info *)(uintptr_t)mbi_addr;
    if (!(mb->flags & 0x08) || !mb->mods_count) return 0;
    const struct mb_module *mod = (const struct mb_module *)(uintptr_t)mb->mods_addr;
    const uint8_t *image = (const uint8_t *)(uintptr_t)mod->start;
    uint32_t image_len = mod->end - mod->start;
    uint32_t entry, stack;
    compat_bundle = 0;
    proc_depth = 0;
    boot_tsc = rdtsc64();
    if (x64_total_ram_bytes >= 4096ull)
        mb_total_frames = (uint32_t)(x64_total_ram_bytes / 4096ull);
    else if ((mb->flags & 1) && mb->mem_upper > 0)
        mb_total_frames = (1024u + mb->mem_upper) / 4u;
    bundle_bytes = image_len;
    {
        const char *nm = "kbash";
        for (int i = 0; nm[i]; i++) proc_names[0][i] = nm[i];
    }
    if (mod->end <= mod->start ||
        (image_len >= 4 && image[0] == 'K' && image[1] == '6' && image[2] == '4' && image[3] == 'B' &&
         compat_bundle_parse(image, image_len, &image, &image_len) < 0))
        return 0;
    const char *argv_bundle[2] = { "kjs", "/bin/kbash" };
    const char *argv_expr[3] = { "kjs", "-e", "console.log('KJS compat user mode')" };
    if (elf32_load_proc(image, image_len, &entry, &stack,
                        compat_bundle ? 2 : 3,
                        compat_bundle ? argv_bundle : argv_expr, 0) < 0)
        return 0;
    x64_enter_compat(entry, stack);
    return 1;
}
