/*
 * mmap/munmap: anonymous memory (demand-zero, compressible like any other
 * user page) and device memory such as the framebuffer (PTE_PHYS: never
 * compressed, never freed).  Each process has a few VMAs in [MMAP_BASE,
 * MMAP_END).
 */
#include "kernel.h"

void vma_reset(struct vmspace *vm)
{
    vm->nvma = 0;
    vm->mmap_next = MMAP_BASE;
}

int vma_anon(struct vmspace *vm, uint32_t addr)
{
    for (uint32_t i = 0; i < vm->nvma; i++)
        if (vm->vma[i].type == VMA_ANON && addr >= vm->vma[i].start && addr < vm->vma[i].end)
            return 1;
    return 0;
}

int sys_mmap(const struct kiwi_mmap *u)
{
    struct kiwi_mmap m;
    struct vmspace *vm = current->vm;
    if (!vm)
        return -ENOMEM;
    if (copy_from_user(&m, u, sizeof m) < 0)
        return -EFAULT;
    uint32_t len = ALIGN_UP(m.len, PAGE_SIZE);
    if (!len || vm->nvma >= sizeof vm->vma / sizeof vm->vma[0])
        return -ENOMEM;
    uint32_t addr = vm->mmap_next;
    if (m.flags & MAP_FIXED) {
        if (!current->compat_win32 || !m.addr || (m.addr & (PAGE_SIZE - 1)) ||
            m.addr < PAGE_SIZE || m.addr > USER_STACK_TOP - USER_STACK_MAX ||
            len > USER_STACK_TOP - USER_STACK_MAX - m.addr)
            return -EINVAL;
        addr = m.addr;
        for (uint32_t i = 0; i < vm->nvma; i++)
            if (addr < vm->vma[i].end && addr + len > vm->vma[i].start)
                return -ENOMEM;
    } else if (len > MMAP_END - vm->mmap_next) {
        return -ENOMEM;
    }

    if (m.flags & MAP_ANON) {
        vm->vma[vm->nvma++] = (struct kiwi_vma){ addr, addr + len, VMA_ANON };
    } else {
        if (m.fd < 0 || m.fd >= NFD || !vm->fds[m.fd])
            return -EBADF;
        struct file *f = vm->fds[m.fd];
        const struct devops *d = f->type == F_DEV ? dev_ops(f->dev) : 0;
        if (!d || !d->mmap)
            return -ENODEV;
        for (uint32_t o = 0; o < len; o += PAGE_SIZE) {
            uint32_t phys = d->mmap(f, m.off + o);
            uint32_t *pte = phys ? vmm_pte(vm->pd, addr + o, 1) : 0;
            if (!pte) {
                vmm_unmap_range(vm, vm->pd, addr, addr + o);
                return phys ? -ENOMEM : -EINVAL;
            }
            *pte = (phys & PAGE_MASK) | PTE_P | PTE_U | PTE_PHYS |
                   ((m.prot & PROT_WRITE) ? PTE_W : 0);
        }
        vm->vma[vm->nvma++] = (struct kiwi_vma){ addr, addr + len, VMA_PHYS };
    }
    if (!(m.flags & MAP_FIXED))
        vm->mmap_next = addr + len + PAGE_SIZE;  /* guard page */
    return (int)addr;
}

int sys_munmap(uint32_t addr, uint32_t len)
{
    struct vmspace *vm = current->vm;
    if (!vm)
        return -EINVAL;
    len = ALIGN_UP(len, PAGE_SIZE);
    for (uint32_t i = 0; i < vm->nvma; i++) {
        struct kiwi_vma *v = &vm->vma[i];
        if (addr >= v->start && addr < v->end) {
            uint32_t end = addr + len > v->end ? v->end : addr + len;
            vmm_unmap_range(vm, vm->pd, addr & PAGE_MASK, end);
            if (addr <= v->start && end >= v->end)
                vm->vma[i] = vm->vma[--vm->nvma];
            return 0;
        }
    }
    return -EINVAL;
}
