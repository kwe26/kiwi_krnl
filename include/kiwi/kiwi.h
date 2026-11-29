/* Kiwi-specific system interfaces (memory compression, processes, tty). */
#ifndef _KIWI_KIWI_H
#define _KIWI_KIWI_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>
#include <kiwi/panic.h>
__BEGIN_DECLS
int      kz_stat(struct kiwi_kzstat *st);
int      kz_ctl(int op, int arg);
int      kiwi_ps(struct kiwi_procinfo *buf, int max);
pid_t    kiwi_spawn(const struct kiwi_spawn *sp);
int      kiwi_poweroff(void);
int      kiwi_set_compat(int mode);

uint32_t kiwi_uptime_ms(void);
int      kiwi_sleep_ms(unsigned ms);
int      tty_set_raw(int fd, int raw);
int      tty_set_fg(int fd, pid_t pgid);
int      tty_get_size(int fd, int *rows, int *cols);
long     kiwi_syscall(long n, long a, long b, long c, long d, long e);

/* threads and TLS.  A thread shares the address space and file table of
 * its creator; tls_base becomes the %fs base (TLS_SEL = 0x33). */
int      kiwi_thread_create(uint32_t entry, uint32_t stack_top, uint32_t arg,
                            uint32_t tls_base);
int      kiwi_set_tls(uint32_t base);
int      kiwi_gettid(void);
/* load %fs with the per-thread selector after kiwi_set_tls() */
static inline void kiwi_tls_use(void)
{
    __asm__ volatile("movw $0x33, %%ax; movw %%ax, %%fs" ::: "eax");
}
/* futex: FUTEX_WAIT / FUTEX_WAKE on a 32-bit word */
int      kiwi_futex(uint32_t *addr, int op, uint32_t val, uint32_t timeout_ms);
int      kiwi_mprotect(void *addr, size_t len, int prot);

/* kernel introspection (see kiwi/kinfo.h) */
int      kinfo(int what, int arg, void *buf, size_t len);
/* read physical memory (RAM, BIOS area, VGA memory...) */
int      kiwi_peek(uint32_t phys, void *buf, size_t len);
__END_DECLS
#endif
