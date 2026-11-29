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
extern void x64_enter_compat(uint32_t eip, uint32_t esp);
extern void x64_compat_fault(void);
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
    gate_set(&idt[14], (uint64_t)(uintptr_t)x64_compat_fault, 0x8e);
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
#define COMPAT_WINDOW_SIZE 0x00800000u
#define COMPAT_WINDOW_PTS  4u
static uint64_t loader_pd[512] __attribute__((aligned(4096)));
static uint64_t loader_pt[COMPAT_WINDOW_PTS][512] __attribute__((aligned(4096)));
static uint8_t loader_pages[COMPAT_WINDOW_PTS * 512][4096] __attribute__((aligned(4096)));
static uint32_t loader_window;
uint32_t x64_compat_brk;
uint32_t x64_compat_brk_floor;
uint32_t x64_compat_brk_limit;

static inline void invlpg64(uint64_t address)
{
    __asm__ volatile ("invlpg (%0)" :: "r"(address) : "memory");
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
    /* The low 1 GiB uses the bootstrap PD. Preserve its kernel identity
     * mappings and replace only the selected user slots. */
    if (pdpt_index == 0)
        x64_pdpt[0] |= 0x004;
    else
        x64_pdpt[pdpt_index] = ((uint64_t)(uintptr_t)loader_pd & ~0xfffull) | 0x007;
    for (uint32_t p = 0; p < COMPAT_WINDOW_PTS; p++) {
        uint64_t *pd = pdpt_index == 0 ? x64_pd : loader_pd;
        pd[pd_index + p] = ((uint64_t)(uintptr_t)loader_pt[p] & ~0xfffull) | 0x007;
        for (uint32_t i = 0; i < 512; i++) {
            uint32_t page = p * 512 + i;
            loader_pt[p][i] = ((uint64_t)(uintptr_t)loader_pages[page] & ~0xfffull) | 0x007;
            invlpg64(window + page * 4096u);
        }
    }
    return 0;
}
static uint8_t *map_user_page(uint32_t va)
{
    if (map_user_window(va) < 0)
        return 0;
    return loader_pages[(va - loader_window) >> 12];
}
static int elf32_load(const uint8_t *file, uint32_t len, uint32_t *entry, uint32_t *stack)
{
    if (len < sizeof(struct elf32_hdr)) return -1;
    const struct elf32_hdr *h = (const struct elf32_hdr *)file;
    if (h->ident[0] != 0x7f || h->ident[1] != 'E' || h->ident[2] != 'L' ||
        h->ident[3] != 'F' || h->ident[4] != 1 || h->machine != 3 ||
        h->phentsize != sizeof(struct elf32_phdr) || h->phoff > len ||
        h->phnum > (len - h->phoff) / sizeof(struct elf32_phdr))
        return -1;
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
    x64_compat_brk_limit = loader_window + COMPAT_WINDOW_SIZE - 0x1000u;
    /* Bootstrap KJS with an expression, rather than its filesystem-backed
     * REPL, until the ramfs syscall path is available. Other ELF programs
     * simply ignore these conventional argv values. */
    {
        const char *a0 = "kjs";
        const char *a1 = "-e";
        const char *a2 = "console.log('KJS compat user mode')";
        uint32_t ap[3] = { loader_window + COMPAT_WINDOW_SIZE - 0x2000u, loader_window + COMPAT_WINDOW_SIZE - 0x1ff0u,
                           loader_window + COMPAT_WINDOW_SIZE - 0x1fe0u };
        const char *src[3] = { a0, a1, a2 };
        for (uint32_t a = 0; a < 3; a++)
            for (uint32_t j = 0; ; j++) {
                *(uint8_t *)(uintptr_t)(ap[a] + j) = src[a][j];
                if (!src[a][j]) break;
            }
        /* crt0 expects [esp]=argc, [esp+4]=argv, [esp+8]=envp. */
        uint32_t *initial = (uint32_t *)(uintptr_t)(loader_window + COMPAT_WINDOW_SIZE - 0x2040u);
        initial[0] = 3;
        initial[1] = (uint32_t)(uintptr_t)&initial[4];
        initial[2] = (uint32_t)(uintptr_t)&initial[8];
        initial[3] = 0;
        initial[4] = ap[0];
        initial[5] = ap[1];
        initial[6] = ap[2];
        initial[7] = 0;
        initial[8] = 0;
        *stack = (uint32_t)(uintptr_t)initial;
    }
    /* Enter through a tiny i386 trampoline so a KJS hand-off is observable
     * on serial before the existing ELF entry point takes over. */
    {
        uint32_t original_entry = h->entry;
        uint32_t trampoline = loader_window + COMPAT_WINDOW_SIZE - 0x3000u;
        uint32_t message = loader_window + COMPAT_WINDOW_SIZE - 0x1e00u;
        static const char text[] = "KJS: compat process entered\n";
        uint8_t *p = (uint8_t *)(uintptr_t)trampoline;
        for (uint32_t i = 0; i < sizeof text; i++)
            *(uint8_t *)(uintptr_t)(message + i) = (uint8_t)text[i];
        /* mov eax,4; mov ebx,1; mov ecx,message; mov edx,len; int 80;
         * mov eax,entry; jmp eax */
        uint8_t code[] = { 0xb8,4,0,0,0, 0xbb,1,0,0,0, 0xb9,0,0,0,0,
                           0xba,(uint8_t)(sizeof text - 1),0,0,0, 0xcd,0x80,
                           0xb8,0,0,0,0, 0xff,0xe0 };
        code[11] = (uint8_t)message; code[12] = (uint8_t)(message >> 8);
        code[13] = (uint8_t)(message >> 16); code[14] = (uint8_t)(message >> 24);
        code[23] = (uint8_t)original_entry; code[24] = (uint8_t)(original_entry >> 8);
        code[25] = (uint8_t)(original_entry >> 16); code[26] = (uint8_t)(original_entry >> 24);
        for (uint32_t i = 0; i < sizeof code; i++) p[i] = code[i];
        *entry = trampoline;
    }
    return 0;
}
/* Return 1 only when a Multiboot module was accepted and entered. */
int x64_compat_elf_start(uint32_t mbi_addr)
{
    const struct mb_info *mb = (const struct mb_info *)(uintptr_t)mbi_addr;
    if (!(mb->flags & 0x08) || !mb->mods_count) return 0;
    const struct mb_module *mod = (const struct mb_module *)(uintptr_t)mb->mods_addr;
    uint32_t entry, stack;
    if (mod->end <= mod->start || elf32_load((const uint8_t *)(uintptr_t)mod->start,
                                             mod->end - mod->start, &entry, &stack) < 0)
        return 0;
    x64_enter_compat(entry, stack);
    return 1;
}
