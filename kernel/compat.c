/* Live Linux -> Kiwi syscall translation trace (/dev/compat). */
#include "kernel.h"
#include <kiwi/compat.h>

static struct kiwi_compat_trace trace_ring[COMPAT_TRACE_MAX];
static uint32_t trace_sequence;

static void copy_name(char *dst, const char *src, size_t n)
{
    size_t i = 0; if (n == 0) return;
    while (i + 1 < n && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

void compat_trace_record(uint32_t linux_nr, uint32_t kiwi_nr, const char *linux_name, const char *kiwi_name,
                         uint32_t arg0, uint32_t arg1, uint32_t arg2, int result)
{
    struct kiwi_compat_trace *e = &trace_ring[trace_sequence % COMPAT_TRACE_MAX];
    memset(e, 0, sizeof *e);
    e->sequence = trace_sequence++; e->pid = current ? current->pid : 0;
    e->linux_nr = linux_nr; e->kiwi_nr = kiwi_nr;
    e->arg0 = arg0; e->arg1 = arg1; e->arg2 = arg2; e->result = result;
    copy_name(e->linux_name, linux_name, sizeof e->linux_name);
    copy_name(e->kiwi_name, kiwi_name, sizeof e->kiwi_name);
    kprintf("compat[%d] L%s(%u,%u,%u) -> K%s(%u) = %d\n", e->pid, linux_name, arg0, arg1, arg2,
            kiwi_name, kiwi_nr, result);
}

static int compat_read(struct file *f, uint8_t *u, uint32_t n)
{
    if (!user_ok(u, n)) return -EFAULT;
    uint32_t count = n / sizeof(struct kiwi_compat_trace); if (!count) return 0;
    uint32_t seq = trace_sequence; uint32_t start = f->off;
    if (start + COMPAT_TRACE_MAX < seq) start = seq - COMPAT_TRACE_MAX;
    uint32_t available = seq > start ? seq - start : 0; if (available > count) available = count;
    for (uint32_t i = 0; i < available; i++) {
        uint32_t seq_index = start + i;
        memcpy(u + i * sizeof(struct kiwi_compat_trace), &trace_ring[seq_index % COMPAT_TRACE_MAX], sizeof(struct kiwi_compat_trace));
    }
    f->off = start + available;
    return (int)(available * sizeof(struct kiwi_compat_trace));
}

static int compat_ioctl(struct file *f, int req, uint32_t arg)
{
    (void)f; (void)arg;
    if (req == COMPAT_TRACE_GET_SEQ) return (int)trace_sequence;
    if (req == COMPAT_TRACE_CLEAR) { memset(trace_ring, 0, sizeof trace_ring); trace_sequence = 0; return 0; }
    return -ENOTTY;
}

const struct devops compat_devops = { .name = "compat", .read = compat_read, .ioctl = compat_ioctl };