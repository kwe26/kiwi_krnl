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
extern void x64_enter_compat(void);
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
    gate_set(&idt[0x80], (uint64_t)(uintptr_t)x64_compat_int80, 0xee); /* DPL 3 */

    struct x64_desc_ptr gdtr = { sizeof gdt - 1, (uint64_t)(uintptr_t)gdt };
    struct x64_desc_ptr idtr = { sizeof idt - 1, (uint64_t)(uintptr_t)idt };
    load_gdt(&gdtr);
    load_tss();
    load_idt(&idtr);
}

/* A page-aligned i386 task: int $0x80 is the unmodified Kiwi user ABI. */
static uint8_t compat_code[4096] __attribute__((aligned(4096))) =
    { 0xb8, 0x09, 0x00, 0x00, 0x00, 0xcd, 0x80, 0xeb, 0xfe };
static uint8_t compat_stack[4096] __attribute__((aligned(4096)));

static inline void invlpg64(uint64_t address)
{
    __asm__ volatile ("invlpg (%0)" :: "r"(address) : "memory");
}

/* Map only two U/S pages below 4 GiB. The existing low identity map remains
 * supervisor-only; this is the first per-process-compatible user mapping. */
void x64_compat_smoke_start(void)
{
    x64_pml4[0] |= 0x004;
    x64_pdpt[0] |= 0x004;
    x64_pd[2] = ((uint64_t)(uintptr_t)x64_pt_compat & ~0xfffull) | 0x007;
    x64_pt_compat[0] = ((uint64_t)(uintptr_t)compat_code & ~0xfffull) | 0x007;
    x64_pt_compat[1] = ((uint64_t)(uintptr_t)compat_stack & ~0xfffull) | 0x007;
    invlpg64(0x00400000);
    invlpg64(0x00401000);
    x64_enter_compat();
}
