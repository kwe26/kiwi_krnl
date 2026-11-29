/*
 * Processes and threads: creation (fork / exec / spawn / thread), ELF
 * loading with #! scripts, exit/wait, a round-robin scheduler and the idle
 * thread.
 *
 * An address space (struct vmspace) is shared by a process and all of its
 * threads, and is reference counted.  Threads get their own kernel stack,
 * register frame and TLS base (%fs).
 *
 * The kernel is not preemptible: interrupts are off while in kernel mode
 * (except in the idle thread), and the timer only forces a reschedule when
 * it interrupts user mode.
 */
#include "kernel.h"

#define KSTACK_SIZE 16384
#define MAX_ARGS    64
#define MAX_ARGLEN  4096
#define FUTEX_WAITERS 64

struct proc procs[NPROC];
struct proc *current;
int need_resched;
static struct proc *idle;
static int next_pid = 1;
static uint8_t fpu_init_state[512] __attribute__((aligned(16)));

/* zombie threads whose kernel stacks can only be freed after we have
 * switched away from them */
static struct proc *dead_list;

struct futex_waiter {
    struct vmspace *vm;
    uint32_t addr;
    struct proc *p;
};

static struct futex_waiter futex_waiters[FUTEX_WAITERS];

extern void switch_context(uint32_t *save, uint32_t new_esp);
extern void trap_return(void);

void proc_init(void)
{
    uint32_t cr0, cr4;
    __asm__ volatile("mov %%cr0,%0" : "=r"(cr0));
    cr0 &= ~(1u << 2);                  /* EM off */
    cr0 |= (1u << 1) | (1u << 5);       /* MP, NE */
    __asm__ volatile("mov %0,%%cr0" :: "r"(cr0));
    __asm__ volatile("mov %%cr4,%0" : "=r"(cr4));
    cr4 |= (1u << 9) | (1u << 10);      /* OSFXSR, OSXMMEXCPT */
    __asm__ volatile("mov %0,%%cr4" :: "r"(cr4));
    __asm__ volatile("fninit; fxsave (%0)" :: "r"(fpu_init_state) : "memory");

    idle = &procs[0];
    idle->state = P_READY;
    strlcpy(idle->name, "idle", sizeof idle->name);
    strlcpy(idle->cwd, "/", sizeof idle->cwd);
    current = idle;
}

struct proc *proc_by_pid(int pid)
{
    for (int i = 0; i < NPROC; i++)
        if (procs[i].state != P_UNUSED && procs[i].pid == pid)
            return &procs[i];
    return 0;
}

/* ---- address spaces ---- */
struct vmspace *vm_create(void)
{
    struct vmspace *vm = kzalloc(sizeof *vm);
    if (!vm)
        return 0;
    vm->pd = vmm_new_pd();
    if (!vm->pd) {
        kfree(vm);
        return 0;
    }
    vm->refs = 1;
    vma_reset(vm);
    return vm;
}

void vm_ref(struct vmspace *vm)
{
    if (vm)
        vm->refs++;
}

static void vm_free(struct vmspace *vm)
{
    for (int i = 0; i < NFD; i++)
        if (vm->fds[i]) {
            file_close(vm->fds[i]);
            vm->fds[i] = 0;
        }
    vmm_free_pd(vm, vm->pd);
    kfree(vm);
}

void vm_unref(struct vmspace *vm)
{
    if (vm && --vm->refs <= 0)
        vm_free(vm);
}

static struct proc *proc_alloc(void)
{
    for (int i = 1; i < NPROC; i++) {
        struct proc *p = &procs[i];
        if (p->state != P_UNUSED)
            continue;
        memset(p, 0, sizeof *p);
        p->kstack = (uint32_t)kmalloc(KSTACK_SIZE);
        p->fpu_raw = kmalloc(512 + 16);
        if (!p->kstack || !p->fpu_raw) {
            kfree((void *)p->kstack);
            kfree(p->fpu_raw);
            return 0;
        }
        p->fpu = (uint8_t *)(((uint32_t)p->fpu_raw + 15) & ~15u);
        memcpy(p->fpu, fpu_init_state, 512);
        p->pid = next_pid++;
        p->state = P_BLOCKED;           /* not runnable until set up */
        return p;
    }
    return 0;
}

static void proc_free(struct proc *p)
{
    if (p->vm) {
        vm_unref(p->vm);
        p->vm = 0;
    }
    kfree((void *)p->kstack);
    kfree(p->fpu_raw);
    p->kstack = 0;
    p->fpu_raw = p->fpu = 0;
    p->state = P_UNUSED;
}

/* build a kernel stack that "returns" to user mode with frame tf */
static void setup_kstack(struct proc *p, const struct regs *tf_src)
{
    uint32_t top = p->kstack + KSTACK_SIZE;
    struct regs *tf = (struct regs *)(top - sizeof(struct regs));
    *tf = *tf_src;
    uint32_t *sp = (uint32_t *)tf;
    *--sp = (uint32_t)trap_return;
    for (int i = 0; i < 4; i++)
        *--sp = 0;                      /* ebp ebx esi edi */
    p->kesp = (uint32_t)sp;
    p->tf = tf;
}

static void user_regs(struct regs *r, uint32_t entry, uint32_t sp)
{
    memset(r, 0, sizeof *r);
    r->gs = r->fs = r->es = r->ds = r->ss = UDATA_SEL;
    r->cs = UCODE_SEL;
    r->eflags = 0x202;
    r->eip = entry;
    r->useresp = sp;
}

/* ---- scheduler ---- */
static void switch_to(struct proc *next)
{
    struct proc *prev = current;
    if (prev->fpu)
        __asm__ volatile("fxsave (%0)" :: "r"(prev->fpu) : "memory");
    current = next;
    if (next->kstack)
        tss_set_kstack(next->kstack + KSTACK_SIZE);
    tls_set_desc(next->tls_base);
    write_cr3(next->vm ? next->vm->pd : kernel_pd);
    if (next->fpu)
        __asm__ volatile("fxrstor (%0)" :: "r"(next->fpu) : "memory");
    switch_context(&prev->kesp, next->kesp);
}

static void reclaim_dead(void)
{
    while (dead_list) {
        struct proc *p = dead_list;
        dead_list = p->next_dead;
        p->next_dead = 0;
        proc_free(p);
    }
}

void schedule(void)
{
    need_resched = 0;
    reclaim_dead();
    int start = (int)(current - procs);
    struct proc *next = 0;
    for (int i = 1; i <= NPROC; i++) {
        struct proc *p = &procs[(start + i) % NPROC];
        if (p != idle && p->state == P_READY) {
            next = p;
            break;
        }
    }
    if (!next)
        next = idle;
    if (next != current)
        switch_to(next);
}

void sleep_on(void *chan)
{
    current->wait_chan = chan;
    current->state = P_BLOCKED;
    schedule();
    current->wait_chan = 0;
}

void wakeup(void *chan)
{
    for (int i = 0; i < NPROC; i++) {
        if (procs[i].state == P_BLOCKED && procs[i].wait_chan == chan) {
            procs[i].state = P_READY;
            need_resched = 1;
        }
    }
}

void wakeup_n(void *chan, int n)
{
    for (int i = 0; i < NPROC && n > 0; i++) {
        if (procs[i].state == P_BLOCKED && procs[i].wait_chan == chan) {
            procs[i].state = P_READY;
            need_resched = 1;
            n--;
        }
    }
}

void idle_loop(void)
{
    for (;;) {
        schedule();
        zram_idle_scan();
        sti();
        hlt();
        cli();
    }
}

/* ---- program loading ---- */
struct elf_hdr {
    uint8_t  ident[16];
    uint16_t type, machine;
    uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct elf_ph {
    uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align;
};

static int write_user(struct vmspace *vm, uint32_t va, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    while (n) {
        uint8_t *pg = vmm_user_page(vm, vm->pd, va, 1);
        if (!pg)
            return -ENOMEM;
        uint32_t o = va & (PAGE_SIZE - 1);
        uint32_t c = PAGE_SIZE - o < n ? PAGE_SIZE - o : n;
        memcpy(pg + o, s, c);
        s += c;
        va += c;
        n -= c;
    }
    return 0;
}

static int load_elf(struct proc *p, struct vmspace *vm, const uint8_t *img, uint32_t len,
                    uint32_t *entry, uint32_t *brk)
{
    const struct elf_hdr *h = (const struct elf_hdr *)img;
    if (len < sizeof *h || memcmp(h->ident, "\177ELF", 4) != 0 ||
        h->ident[4] != 1 || h->machine != 3 || h->type != 2)
        return -ENOEXEC;
    if (h->phoff + (uint32_t)h->phnum * sizeof(struct elf_ph) > len)
        return -ENOEXEC;
    uint32_t end = USER_BASE;
    /* Distinguish Kiwi native ELF from Linux i386 ELF. Linux translation
     * is bound to the running compatd driver; stopping it disables Linux. */
    int auto_linux = h->entry < USER_BASE;
    for (int i = 0; i < h->phnum; i++) {
        const struct elf_ph *ph = (const struct elf_ph *)(img + h->phoff) + i;
        if (ph->type == 3) return -ENOEXEC; /* no dynamic interpreter */
        if (ph->type != 1 || ph->memsz == 0)
            continue;
        if (ph->vaddr < USER_BASE) auto_linux = 1;
        if (auto_linux && (!compatd_running() || p->uid)) return -ENODEV;
        uint32_t min_vaddr = auto_linux ? PAGE_SIZE : USER_BASE;
        if (ph->vaddr < min_vaddr || ph->vaddr + ph->memsz > USER_STACK_TOP - USER_STACK_MAX ||
            ph->filesz > ph->memsz || ph->offset + ph->filesz > len)
            return -ENOEXEC;
        /* touch every page (zeroed), then copy the file-backed part */
        for (uint32_t va = ph->vaddr & PAGE_MASK; va < ph->vaddr + ph->memsz; va += PAGE_SIZE)
            if (!vmm_user_page(vm, vm->pd, va, 1))
                return -ENOMEM;
        int r = write_user(vm, ph->vaddr, img + ph->offset, ph->filesz);
        if (r < 0)
            return r;
        if (ph->vaddr + ph->memsz > end)
            end = ph->vaddr + ph->memsz;
    }
    p->compat_linux = auto_linux;
    *entry = h->entry;
    *brk = ALIGN_UP(end, PAGE_SIZE);
    return 0;
}

/* lay out argc/argv/envp at the top of the new stack */
static int setup_stack(struct vmspace *vm, char **argv, int argc, uint32_t *sp_out)
{
    uint32_t slen = 0;
    for (int i = 0; i < argc; i++)
        slen += strlen(argv[i]) + 1;
    uint32_t hdr = 12 + 4 * (argc + 1) + 4;
    uint32_t size = ALIGN_UP(hdr + slen, 16u);
    uint32_t sp = USER_STACK_TOP - size;
    uint8_t *buf = kzalloc(size);
    if (!buf)
        return -ENOMEM;
    uint32_t *w = (uint32_t *)buf;
    uint32_t argv_va = sp + 12, envp_va = sp + 12 + 4 * (argc + 1);
    w[0] = (uint32_t)argc;
    w[1] = argv_va;
    w[2] = envp_va;
    uint32_t so = hdr;
    for (int i = 0; i < argc; i++) {
        w[3 + i] = sp + so;
        uint32_t l = strlen(argv[i]) + 1;
        memcpy(buf + so, argv[i], l);
        so += l;
    }
    w[3 + argc] = 0;                    /* argv terminator */
    w[4 + argc] = 0;                    /* empty envp */
    int r = write_user(vm, sp, buf, size);
    kfree(buf);
    *sp_out = sp;
    return r;
}

struct image {
    struct vmspace *vm;
    uint32_t entry, sp, brk;
};

static int load_program(struct proc *p, const char *path, char **argv, int argc,
                        struct image *im, int depth)
{
    struct inode *ino = ramfs_lookup(path, p->cwd);
    if (!ino)
        return -ENOENT;
    if (ramfs_isdir(ino))
        return -EISDIR;
    uint32_t len;
    uint8_t *img = ramfs_read_all(ino, &len);
    if (!img)
        return -ENOMEM;

    if (len > 2 && img[0] == '#' && img[1] == '!') {
        /* script: #!interpreter [arg] */
        char line[128];
        uint32_t i = 2, o = 0;
        while (i < len && img[i] == ' ')
            i++;
        while (i < len && img[i] != '\n' && o < sizeof line - 1)
            line[o++] = (char)img[i++];
        line[o] = 0;
        kfree(img);
        while (o > 0 && (line[o - 1] == ' ' || line[o - 1] == '\r'))
            line[--o] = 0;
        if (depth > 2 || !o)
            return -ENOEXEC;
        char *interp = line, *arg = strchr(line, ' ');
        if (arg) {
            *arg++ = 0;
            while (*arg == ' ')
                arg++;
            if (!*arg)
                arg = 0;
        }
        char *nargv[MAX_ARGS + 3];
        int n = 0;
        nargv[n++] = interp;
        if (arg)
            nargv[n++] = arg;
        nargv[n++] = (char *)path;
        for (int k = 1; k < argc && n < MAX_ARGS + 2; k++)
            nargv[n++] = argv[k];
        nargv[n] = 0;
        return load_program(p, interp, nargv, n, im, depth + 1);
    }

    struct vmspace *vm = vm_create();
    int r = vm ? 0 : -ENOMEM;
    if (r == 0)
        r = load_elf(p, vm, img, len, &im->entry, &im->brk);
    kfree(img);
    if (r == 0)
        r = setup_stack(vm, argv, argc, &im->sp);
    if (r < 0) {
        vm_unref(vm);
        return r;
    }
    im->vm = vm;
    return 0;
}

static void set_name(struct proc *p, const char *path, char **argv, int argc)
{
    /* scripts are named after the script, not the interpreter */
    const char *n = argc > 0 ? argv[0] : path;
    const char *s = n;
    for (const char *c = n; *c; c++)
        if (*c == '/')
            s = c + 1;
    strlcpy(p->name, s, sizeof p->name);
}

static void free_argv(char **argv, int argc)
{
    for (int i = 0; i < argc; i++)
        kfree(argv[i]);
}

static int copy_argv(char *const *uargv, char **argv, int *argc)
{
    int n = 0;
    char *tmp = kmalloc(MAX_ARGLEN);
    if (!tmp)
        return -ENOMEM;
    if (uargv) {
        for (;;) {
            char *up;
            if (copy_from_user(&up, uargv + n, sizeof up) < 0) {
                free_argv(argv, n);
                kfree(tmp);
                return -EFAULT;
            }
            if (!up)
                break;
            if (n >= MAX_ARGS || copy_str_from_user(tmp, up, MAX_ARGLEN) < 0 ||
                !(argv[n] = kstrdup(tmp))) {
                free_argv(argv, n);
                kfree(tmp);
                return -E2BIG;
            }
            n++;
        }
    }
    argv[n] = 0;
    *argc = n;
    kfree(tmp);
    return 0;
}

int proc_execve(struct regs *r, const char *path, char *const *uargv)
{
    char *argv[MAX_ARGS + 1];
    int argc;
    int e = copy_argv(uargv, argv, &argc);
    if (e < 0)
        return e;
    struct image im;
    e = load_program(current, path, argv, argc, &im, 0);
    if (e == 0) {
        struct vmspace *old = current->vm;
        current->vm = im.vm;
        write_cr3(im.vm->pd);
        if (old)
            vm_unref(old);
        current->vm->heap_start = current->vm->brk = im.brk;
        current->tls_base = 0;
        current->iopl = 0;
        set_name(current, path, argv, argc);
        user_regs(r, im.entry, im.sp);
        __asm__ volatile("fxrstor (%0)" :: "r"(fpu_init_state));
    }
    free_argv(argv, argc);
    return e;
}

int proc_spawn(const struct kiwi_spawn *sp)
{
    char path[256];
    char *argv[MAX_ARGS + 1];
    int argc, e;
    if ((e = copy_str_from_user(path, sp->path, sizeof path)) < 0)
        return e;
    if ((e = copy_argv(sp->argv, argv, &argc)) < 0)
        return e;
    struct proc *p = proc_alloc();
    if (!p) {
        free_argv(argv, argc);
        return -EAGAIN;
    }
    p->ppid = current->pid;
    p->uid = current->uid;
    p->pgid = sp->pgid == 0 ? current->pgid : sp->pgid < 0 ? p->pid : sp->pgid;
    strlcpy(p->cwd, current->cwd, sizeof p->cwd);
    struct image im;
    e = load_program(p, path, argv, argc, &im, 0);
    if (e < 0) {
        free_argv(argv, argc);
        proc_free(p);
        return e;
    }
    p->vm = im.vm;
    p->vm->heap_start = p->vm->brk = im.brk;
    int map[3] = { sp->fd_in, sp->fd_out, sp->fd_err };
    for (int i = 0; i < 3; i++) {
        int src = map[i] >= 0 ? map[i] : i;
        if (src < NFD && current->vm && current->vm->fds[src])
            p->vm->fds[i] = file_dup(current->vm->fds[src]);
    }
    set_name(p, path, argv, argc);
    free_argv(argv, argc);
    struct regs r;
    user_regs(&r, im.entry, im.sp);
    setup_kstack(p, &r);
    p->state = P_READY;
    return p->pid;
}

int proc_fork(struct regs *r)
{
    struct proc *p = proc_alloc();
    if (!p)
        return -EAGAIN;
    struct vmspace *vm = vm_create();
    if (!vm || vmm_copy_space(vm, vm->pd, current->vm->pd) < 0) {
        if (vm)
            vm_unref(vm);
        proc_free(p);
        return -ENOMEM;
    }
    p->vm = vm;
    p->ppid = current->pid;
    p->uid = current->uid;
    p->pgid = current->pgid;
    vm->heap_start = current->vm->heap_start;
    vm->brk = current->vm->brk;
    p->iopl = current->iopl;
    p->compat_linux = current->compat_linux;
    p->compat_trace = current->compat_trace;
    p->compat_win32 = current->compat_win32;
    p->tls_base = current->tls_base;
    vm->nvma = current->vm->nvma;
    vm->mmap_next = current->vm->mmap_next;
    memcpy(vm->vma, current->vm->vma, sizeof vm->vma);
    strlcpy(p->cwd, current->cwd, sizeof p->cwd);
    strlcpy(p->name, current->name, sizeof p->name);
    for (int i = 0; i < NFD; i++)
        if (current->vm->fds[i])
            vm->fds[i] = file_dup(current->vm->fds[i]);
    __asm__ volatile("fxsave (%0)" :: "r"(p->fpu) : "memory");
    struct regs cr = *r;
    cr.eax = 0;
    setup_kstack(p, &cr);
    p->state = P_READY;
    return p->pid;
}

void proc_start_init(const char *path)
{
    struct proc *p = proc_alloc();
    p->pgid = p->pid;
    strlcpy(p->cwd, "/", sizeof p->cwd);
    char *argv[2] = { (char *)path, 0 };
    struct image im;
    int e = load_program(p, path, argv, 1, &im, 0);
    if (e < 0)
        kpanic(KP_BAD_BOOT, 0, "cannot start %s (error %d)", path, e);
    p->vm = im.vm;
    p->vm->heap_start = p->vm->brk = im.brk;
    for (int i = 0; i < 3; i++)
        p->vm->fds[i] = file_console();
    set_name(p, path, argv, 1);
    struct regs r;
    user_regs(&r, im.entry, im.sp);
    setup_kstack(p, &r);
    p->state = P_READY;
}

void do_exit(int status)
{
    struct proc *p = current;
    if (p->pid == 1)
        kpanic(KP_CRITICAL_PROCESS_DIED, 0, "init exited with status %x", status);
    p->exit_status = status;
    p->state = P_ZOMBIE;
    struct vmspace *vm = p->vm;
    p->vm = 0;
    if (vm) {
        write_cr3(kernel_pd);
        vm_unref(vm);
    }
    /* threads have no parent to wait for them: their kernel stack can only
     * be released once we are running somewhere else */
    if (p->is_thread) {
        p->next_dead = dead_list;
        dead_list = p;
    } else {
        struct proc *init = proc_by_pid(1);
        for (int i = 0; i < NPROC; i++) {
            if (procs[i].state != P_UNUSED && procs[i].ppid == p->pid) {
                procs[i].ppid = 1;
                if (procs[i].state == P_ZOMBIE)
                    wakeup(init);
            }
        }
        struct proc *parent = proc_by_pid(p->ppid);
        if (parent)
            wakeup(parent);
    }
    wakeup(p);
    schedule();
    kpanic(KP_SCHEDULER_FAULT, 0, "zombie scheduled");
}

int proc_waitpid(int pid, int *ustatus, int options)
{
    for (;;) {
        int have = 0;
        for (int i = 0; i < NPROC; i++) {
            struct proc *c = &procs[i];
            if (c->state == P_UNUSED || c == idle || c->is_thread || c->ppid != current->pid)
                continue;
            if (pid > 0 && c->pid != pid)
                continue;
            have = 1;
            if (c->state == P_ZOMBIE) {
                int cpid = c->pid, st = c->exit_status;
                proc_free(c);
                if (ustatus && copy_to_user(ustatus, &st, sizeof st) < 0)
                    return -EFAULT;
                return cpid;
            }
        }
        if (!have)
            return -ECHILD;
        if (options & WNOHANG)
            return 0;
        sleep_on(current);
        if (current->killed)
            return -EINTR;
    }
}

int proc_kill(int pid, int sig)
{
    struct proc *p = proc_by_pid(pid);
    if (!p || p == idle || p->state == P_ZOMBIE)
        return -ESRCH;
    if (p->pid == 1)
        return -EPERM;
    if (sig == 0)
        return 0;
    if (p->pid == gpu_driver_pid()) return -EPERM;
    p->killed = sig;
    if (p->state == P_BLOCKED) {
        p->wake_tick = 0;
        p->state = P_READY;
        need_resched = 1;
    }
    return 0;
}

void proc_kill_pgrp(int pgid)
{
    for (int i = 1; i < NPROC; i++)
        if (procs[i].state != P_UNUSED && procs[i].pgid == pgid)
            proc_kill(procs[i].pid, SIGINT);
}

int proc_list(struct kiwi_procinfo *buf, int max)
{
    int n = 0;
    for (int i = 0; i < NPROC && n < max; i++) {
        struct proc *p = &procs[i];
        if (p->state == P_UNUSED)
            continue;
        struct kiwi_procinfo pi;
        memset(&pi, 0, sizeof pi);
        pi.pid = p->pid;
        pi.ppid = p->ppid;
        pi.pgid = p->pgid;
        pi.state = p->state == P_ZOMBIE ? PSTATE_ZOMBIE :
                   p->state == P_BLOCKED ? PSTATE_BLOCKED : PSTATE_RUNNING;
        pi.resident = p->vm ? p->vm->resident : 0;
        pi.compressed = p->vm ? p->vm->compressed : 0;
        pi.ticks = p->ticks;
        strlcpy(pi.name, p->name, sizeof pi.name);
        if (copy_to_user(buf + n, &pi, sizeof pi) < 0)
            return -EFAULT;
        n++;
    }
    return n;
}

int proc_sbrk(int incr)
{
    struct vmspace *vm = current->vm;
    if (!vm)
        return -ENOMEM;
    uint32_t old = vm->brk, nb = old + (uint32_t)incr;
    if ((incr > 0 && nb < old) || (incr < 0 && nb > old) ||
        nb < vm->heap_start || nb > MMAP_BASE)
        return -ENOMEM;
    if (nb < old)
        vmm_unmap_range(vm, vm->pd, ALIGN_UP(nb, PAGE_SIZE), ALIGN_UP(old, PAGE_SIZE));
    vm->brk = nb;
    return (int)old;
}

/* ---- threads and TLS ---- */
int proc_thread_create(uint32_t entry, uint32_t stack_top, uint32_t arg, uint32_t tls_base)
{
    if (!current->vm || !entry || stack_top < USER_BASE || stack_top > USER_END)
        return -EINVAL;
    struct proc *p = proc_alloc();
    if (!p)
        return -EAGAIN;
    vm_ref(current->vm);
    p->vm = current->vm;
    p->ppid = current->pid;
    p->uid = current->uid;
    p->pgid = current->pgid;
    p->iopl = current->iopl;
    p->compat_linux = current->compat_linux;
    p->compat_trace = current->compat_trace;
    p->compat_win32 = current->compat_win32;
    p->tls_base = tls_base;
    p->is_thread = 1;
    strlcpy(p->cwd, current->cwd, sizeof p->cwd);
    strlcpy(p->name, current->name, sizeof p->name);

    /* entry(arg) with a zero return address */
    uint32_t sp = (stack_top - 8) & ~15u;
    uint8_t *pg = vmm_user_page(p->vm, p->vm->pd, sp, 1);
    if (!pg) {
        proc_free(p);
        return -ENOMEM;
    }
    uint32_t *stk = (uint32_t *)(pg + (sp & (PAGE_SIZE - 1)));
    stk[0] = 0;                         /* return address */
    stk[1] = arg;
    struct regs r;
    user_regs(&r, entry, sp + 4);
    if (tls_base)
        r.fs = TLS_SEL;
    setup_kstack(p, &r);
    p->state = P_READY;
    return p->pid;
}

int proc_set_thread_area(uint32_t base)
{
    if (base >= USER_END)
        return -EINVAL;
    current->tls_base = base;
    tls_set_desc(base);
    return 0;
}

int proc_futex(uint32_t *uaddr, int op, uint32_t val, uint32_t timeout_ms)
{
    int cmd = op & 0x7f;
    struct vmspace *vm = current->vm;
    if (!vm || !user_ok(uaddr, 4))
        return -EFAULT;
    if (cmd == 0 || cmd == 9) {                 /* FUTEX_WAIT */
        if (*uaddr != val)
            return -EAGAIN;
        int slot = -1;
        for (int i = 0; i < FUTEX_WAITERS; i++)
            if (!futex_waiters[i].p) { slot = i; break; }
        if (slot < 0)
            return -EAGAIN;
        futex_waiters[slot].vm = vm;
        futex_waiters[slot].addr = (uint32_t)uaddr;
        futex_waiters[slot].p = current;
        current->wait_chan = &futex_waiters[slot];
        current->state = P_BLOCKED;
        current->wake_tick = timeout_ms ? ticks + (timeout_ms + 9) / 10 + 1 : 0;
        schedule();
        current->wait_chan = 0;
        current->wake_tick = 0;
        futex_waiters[slot].p = 0;
        futex_waiters[slot].vm = 0;
        if (current->killed)
            return -EINTR;
        return *uaddr == val ? -EAGAIN : 0;
    }
    if (cmd == 1 || cmd == 10) {                /* FUTEX_WAKE */
        int woken = 0;
        for (int i = 0; i < FUTEX_WAITERS && woken < (int)val; i++) {
            struct futex_waiter *w = &futex_waiters[i];
            if (w->p && w->vm == vm && w->addr == (uint32_t)uaddr) {
                w->p->wake_tick = 0;
                w->p->state = P_READY;
                need_resched = 1;
                woken++;
            }
        }
        return woken;
    }
    return -ENOSYS;
}

int proc_mprotect(uint32_t addr, uint32_t len, int prot)
{
    struct vmspace *vm = current->vm;
    if (!vm || !len || addr < PAGE_SIZE || addr + len < addr || addr + len > USER_END)
        return -EINVAL;
    return vmm_protect(vm, vm->pd, addr, len, prot);
}

/* ---- exported helpers for SYS_thread ---- */
int proc_gettid(void)
{
    return current->pid;
}
