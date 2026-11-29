/*
 * /dev/shm: named shared memory segments.  A segment is a list of
 * physical frames; mmap() maps them as device memory (PTE_PHYS), so they
 * are shared, never compressed and never freed by the address-space
 * teardown.  The segment itself is freed when the last descriptor bound
 * to it closes.  The window server and its clients exchange pixels here.
 */
#include "kernel.h"
#include <kiwi/shm.h>

struct shm_seg {
    char      name[SHM_NAME_MAX];
    uint32_t  npages;
    uint32_t *pages;            /* physical addresses */
    uint32_t  refs;
    int       creator;
};

static struct shm_seg segs[SHM_MAX_SEGS];

static struct shm_seg *seg_of(struct file *f)
{
    return f->devdata > 0 && f->devdata <= SHM_MAX_SEGS && segs[f->devdata - 1].refs
               ? &segs[f->devdata - 1] : 0;
}

static int seg_grow(struct shm_seg *s, uint32_t size)
{
    if (size > SHM_MAX_SIZE)
        return -EFBIG;
    uint32_t want = ALIGN_UP(size, PAGE_SIZE) / PAGE_SIZE;
    if (want <= s->npages)
        return 0;
    uint32_t *np = krealloc(s->pages, want * sizeof *np);
    if (!np)
        return -ENOMEM;
    s->pages = np;
    while (s->npages < want) {
        uint32_t pa = pmm_alloc();
        if (!pa)
            return -ENOMEM;
        memset((void *)pa, 0, PAGE_SIZE);
        s->pages[s->npages++] = pa;
    }
    return 0;
}

static void seg_release(struct shm_seg *s)
{
    if (--s->refs)
        return;
    for (uint32_t i = 0; i < s->npages; i++)
        pmm_free(s->pages[i]);
    kfree(s->pages);
    memset(s, 0, sizeof *s);
}

static int shm_open_seg(struct file *f, uint32_t uarg)
{
    struct kiwi_shm_open o;
    if (copy_from_user(&o, (void *)uarg, sizeof o) < 0)
        return -EFAULT;
    o.name[SHM_NAME_MAX - 1] = 0;
    if (!o.name[0])
        return -EINVAL;
    if (seg_of(f))
        return -EBUSY;                          /* one segment per descriptor */
    int free_slot = -1;
    for (int i = 0; i < SHM_MAX_SEGS; i++) {
        if (segs[i].refs && strcmp(segs[i].name, o.name) == 0) {
            if ((o.flags & SHM_CREATE) && (o.flags & SHM_EXCL))
                return -EEXIST;
            segs[i].refs++;
            f->devdata = i + 1;
            return (int)(segs[i].npages * PAGE_SIZE);
        }
        if (!segs[i].refs && free_slot < 0)
            free_slot = i;
    }
    if (!(o.flags & SHM_CREATE))
        return -ENOENT;
    if (free_slot < 0)
        return -ENOSPC;
    struct shm_seg *s = &segs[free_slot];
    memset(s, 0, sizeof *s);
    strlcpy(s->name, o.name, sizeof s->name);
    s->refs = 1;
    s->creator = current ? current->pid : 0;
    int r = seg_grow(s, o.size);
    if (r < 0) {
        seg_release(s);
        return r;
    }
    f->devdata = free_slot + 1;
    return (int)(s->npages * PAGE_SIZE);
}

static int shm_ioctl(struct file *f, int req, uint32_t arg)
{
    struct shm_seg *s = seg_of(f);
    switch (req) {
    case SHM_OPEN:
        return shm_open_seg(f, arg);
    case SHM_RESIZE:
        if (!s)
            return -EINVAL;
        return seg_grow(s, arg) < 0 ? -ENOMEM : (int)(s->npages * PAGE_SIZE);
    case SHM_STAT: {
        if (!s)
            return -EINVAL;
        struct kiwi_shm_stat st;
        memset(&st, 0, sizeof st);
        strlcpy(st.name, s->name, sizeof st.name);
        st.size = s->npages * PAGE_SIZE;
        st.refs = s->refs;
        st.creator = s->creator;
        return copy_to_user((void *)arg, &st, sizeof st);
    }
    }
    return -ENOTTY;
}

static int shm_dev_open(struct file *f)
{
    f->devdata = 0;
    return 0;
}

static void shm_close(struct file *f)
{
    struct shm_seg *s = seg_of(f);
    if (s)
        seg_release(s);
    f->devdata = 0;
}

static uint32_t shm_mmap(struct file *f, uint32_t off)
{
    struct shm_seg *s = seg_of(f);
    if (!s || off / PAGE_SIZE >= s->npages)
        return 0;
    return s->pages[off / PAGE_SIZE];
}

/* reading an unbound descriptor lists the segments */
static int shm_read(struct file *f, uint8_t *u, uint32_t n)
{
    char buf[4096];
    int len = ksnprintf(buf, sizeof buf, "%-32s %8s %4s %5s\n", "NAME", "SIZE", "REFS", "PID");
    for (int i = 0; i < SHM_MAX_SEGS && len < (int)sizeof buf - 64; i++)
        if (segs[i].refs)
            len += ksnprintf(buf + len, sizeof buf - len, "%-32s %8d %4d %5d\n", segs[i].name,
                             segs[i].npages * PAGE_SIZE, segs[i].refs, segs[i].creator);
    if (f->off >= (uint32_t)len)
        return 0;
    uint32_t c = (uint32_t)len - f->off < n ? (uint32_t)len - f->off : n;
    memcpy(u, buf + f->off, c);
    f->off += c;
    return (int)c;
}

const struct devops shm_devops = { "shm", shm_dev_open, shm_close, shm_read, 0, shm_ioctl, shm_mmap };
