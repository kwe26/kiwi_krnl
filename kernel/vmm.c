/*
 * Paging.  Physical memory is identity mapped with 4MB pages in every
 * address space (supervisor only).  User space lives in [1GB, 3GB) and is
 * built from 4KB pages that may be resident, compressed in zram (PTE_Z),
 * or demand-zero (heap/stack, not yet touched).
 */
#include "kernel.h"

uint32_t kernel_pd;
uint32_t kframe_alloc(void);

#define PD(pd) ((uint32_t *)(pd))
#define KERNEL_PDES 256          /* PDEs below USER_BASE are shared */

void vmm_init(void)
{
    kernel_pd = kframe_alloc();
    uint32_t *pd = PD(kernel_pd);
    memset(pd, 0, PAGE_SIZE);
    uint32_t n4m = (pmm_max_frame * PAGE_SIZE + (4u << 20) - 1) >> 22;
    if (n4m > KERNEL_PDES)
        n4m = KERNEL_PDES;
    for (uint32_t i = 0; i < n4m; i++)
        pd[i] = (i << 22) | PTE_P | PTE_W | PTE_PS;

    uint32_t cr4;
    __asm__ volatile("mov %%cr4,%0" : "=r"(cr4));
    cr4 |= 0x10;                                /* PSE */
    __asm__ volatile("mov %0,%%cr4" :: "r"(cr4));
    write_cr3(kernel_pd);
    uint32_t cr0;
    __asm__ volatile("mov %%cr0,%0" : "=r"(cr0));
    cr0 |= 0x80010000;                          /* PG | WP */
    __asm__ volatile("mov %0,%%cr0" :: "r"(cr0));
}

/* Map a physical MMIO range into shared kernel space. */
void vmm_map_mmio(uint32_t phys, uint32_t size)
{
    uint32_t *pd = PD(kernel_pd);
    uint32_t first = phys & ~0x3FFFFFu;
    uint32_t last = (phys + size - 1) & ~0x3FFFFFu;
    for (uint32_t pa = first; pa <= last; pa += 0x400000u) {
        pd[pa >> 22] = pa | PTE_P | PTE_W | PTE_PS;
        invlpg(pa);
    }
}

uint32_t vmm_new_pd(void)
{
    uint32_t pd = kframe_alloc();
    if (!pd)
        return 0;
    memcpy(PD(pd), PD(kernel_pd), PAGE_SIZE);      /* share kernel MMIO too */
    return pd;
}

uint32_t *vmm_pte(uint32_t pd, uint32_t va, int create)
{
    uint32_t *pde = &PD(pd)[va >> 22];
    if (!(*pde & PTE_P)) {
        if (!create)
            return 0;
        uint32_t pt = kframe_alloc();
        if (!pt)
            return 0;
        memset((void *)pt, 0, PAGE_SIZE);
        *pde = pt | PTE_P | PTE_W | PTE_U;
    }
    return &((uint32_t *)(*pde & PAGE_MASK))[(va >> 12) & 1023];
}

/*
 * Make the user page at va present and return a kernel pointer to it.
 * The pointer is only valid until the next frame allocation (which may
 * compress this very page).
 */
uint8_t *vmm_user_page(struct vmspace *vm, uint32_t pd, uint32_t va, int alloc)
{
    va &= PAGE_MASK;
    uint32_t *pte = vmm_pte(pd, va, alloc);
    if (!pte)
        return 0;
    if (*pte & PTE_P) {
        *pte |= PTE_A;
        return (uint8_t *)(*pte & PAGE_MASK);
    }
    if (*pte & PTE_Z) {
        if (zram_page_in(vm, pd, va, pte) < 0)
            return 0;
        return (uint8_t *)(*pte & PAGE_MASK);
    }
    if (!alloc)
        return 0;
    uint32_t f = uframe_alloc(vm, pd, va);
    if (!f)
        return 0;
    memset((void *)f, 0, PAGE_SIZE);
    *pte = f | PTE_P | PTE_W | PTE_U | PTE_A;
    return (uint8_t *)f;
}

void vmm_unmap_range(struct vmspace *vm, uint32_t pd, uint32_t start, uint32_t end)
{
    int cur = read_cr3() == pd;
    for (uint32_t va = start & PAGE_MASK; va < end; ) {
        uint32_t *pde = &PD(pd)[va >> 22];
        if (!(*pde & PTE_P)) {
            va = (va & ~0x3FFFFFu) + 0x400000u;
            continue;
        }
        if (*pde & PTE_PS) {                 /* shared kernel 4MB mapping */
            va = (va & ~0x3FFFFFu) + 0x400000u;
            continue;
        }
        uint32_t *pte = vmm_pte(pd, va, 0);
        if (*pte & PTE_PHYS) {
            /* device memory: just drop the mapping */
        } else if (*pte & PTE_P) {
            uframe_release(*pte & PAGE_MASK);
        } else if (*pte & PTE_Z) {
            zram_slot_free(*pte >> 12);
            if (vm)
                vm->compressed--;
        }
        *pte = 0;
        if (cur)
            invlpg(va);
        va += PAGE_SIZE;
    }
}

void vmm_free_pd(struct vmspace *vm, uint32_t pd)
{
    if (!pd)
        return;
    vmm_unmap_range(vm, pd, PAGE_SIZE, USER_END);   /* Linux below USER_BASE too */
    for (int i = 0; i < 1024; i++) {
        if ((PD(pd)[i] & PTE_P) && !(PD(pd)[i] & PTE_PS))
            pmm_free(PD(pd)[i] & PAGE_MASK);
    }
    pmm_free(pd);
}

/* fork: duplicate the user half of spd into dpd.  Compressed pages are
 * shared copy-free by bumping the zram slot reference count. */
int vmm_copy_space(struct vmspace *dst, uint32_t dpd, uint32_t spd)
{
    for (uint32_t va = PAGE_SIZE; va < USER_END; ) {       /* include Linux low linked images */
        if (!(PD(spd)[va >> 22] & PTE_P)) {
            va = (va & ~0x3FFFFFu) + 0x400000u;
            continue;
        }
        if (PD(spd)[va >> 22] & PTE_PS) { va = (va & ~0x3FFFFFu) + 0x400000u; continue; }
        uint32_t *spte = vmm_pte(spd, va, 0);
        if (*spte & (PTE_P | PTE_Z)) {
            uint32_t *dpte = vmm_pte(dpd, va, 1);
            if (!dpte)
                return -ENOMEM;
            if (*spte & PTE_PHYS) {
                *dpte = *spte;                  /* device memory is shared */
            } else if (*spte & PTE_P) {
                uint32_t f = uframe_alloc(dst, dpd, va);
                if (!f)
                    return -ENOMEM;
                spte = vmm_pte(spd, va, 0);     /* may have been compressed */
                if (*spte & PTE_P) {
                    memcpy((void *)f, (void *)(*spte & PAGE_MASK), PAGE_SIZE);
                    *dpte = f | (*spte & (PTE_U | PTE_W)) | PTE_P | PTE_A;
                } else {
                    uframe_release(f);
                    goto share;
                }
            } else {
share:
                zram_slot_dup(*spte >> 12);
                *dpte = *spte;
                dst->compressed++;
            }
        }
        va += PAGE_SIZE;
    }
    return 0;
}

int vmm_protect(struct vmspace *vm, uint32_t pd, uint32_t addr, uint32_t len, int prot)
{
    int cur = read_cr3() == pd;
    uint32_t end = addr + len;
    for (uint32_t va = addr & PAGE_MASK; va < end; va += PAGE_SIZE) {
        uint32_t *pte = vmm_pte(pd, va, 0);
        if (!pte || !(*pte & (PTE_P | PTE_Z)))
            continue;
        if (prot == 0) {                    /* PROT_NONE: drop the mapping */
            if (*pte & PTE_PHYS) {
                /* keep device mappings */
            } else if (*pte & PTE_P) {
                uframe_release(*pte & PAGE_MASK);
            } else if (*pte & PTE_Z) {
                zram_slot_free(*pte >> 12);
                if (vm)
                    vm->compressed--;
            }
            *pte = 0;
        } else if (prot & 2) {              /* PROT_WRITE */
            *pte |= PTE_W;
        } else {
            *pte &= ~PTE_W;
        }
        if (cur)
            invlpg(va);
    }
    return 0;
}

void page_fault(struct regs *r)
{
    uint32_t addr = read_cr2();
    struct proc *p = current;

    struct vmspace *vm = p ? p->vm : 0;
    if (vm && vm->pd &&
        addr >= (p && (p->compat_linux || p->compat_win32) ? PAGE_SIZE : USER_BASE) &&
        addr < USER_END) {
        uint32_t *pte = vmm_pte(vm->pd, addr, 0);
        if (pte && (*pte & PTE_Z)) {
            if (zram_page_in(vm, vm->pd, addr & PAGE_MASK, pte) == 0)
                return;
            kprintf("%s[%d]: out of memory paging in %x\n", p->name, p->pid, addr);
            do_exit(9);
        }
        int demand = (addr >= vm->heap_start && addr < vm->brk) ||
                     (addr >= USER_STACK_TOP - USER_STACK_MAX) || vma_anon(vm, addr);
        if (demand && !(pte && (*pte & PTE_P))) {
            if (vmm_user_page(vm, vm->pd, addr, 1))
                return;
            kprintf("%s[%d]: out of memory at %x\n", p->name, p->pid, addr);
            do_exit(9);
        }
    }
    if ((r->cs & 3) == 3 || (vm && vm->pd && addr >= USER_BASE)) {
        kprintf("\033[31m%s[%d]: segmentation fault at %x (eip=%x err=%x)\033[0m\n",
                p ? p->name : "?", p ? p->pid : -1, addr, r->eip, r->err);
        do_exit(11);
    }
    kpanic(KP_KERNEL_PAGE_FAULT, r, "kernel %s %s address %x",
           r->err & 2 ? "write to" : "read from",
           r->err & 1 ? "protected" : "unmapped", addr);
}
