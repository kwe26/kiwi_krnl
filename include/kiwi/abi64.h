/*
 * Kiwi x86_64 kernel <-> userland ABI.
 *
 * This ABI is intentionally distinct from kiwi/abi.h.  The existing i386
 * ABI remains frozen for compatibility-mode processes while native x86_64
 * programs use 64-bit pointers, sizes, offsets, and syscall registers.
 */
#ifndef _KIWI_ABI64_H
#define _KIWI_ABI64_H

#include <stdint.h>

#define KIWI_ABI64_VERSION 1u

/* Native x86_64 syscall instruction ABI:
 * rax = number; rdi, rsi, rdx, r10, r8, r9 = arguments; rax = result.
 * Negative results in [-4095,-1] are errno values. */
#define KIWI64_SYSCALL_EXIT       1
#define KIWI64_SYSCALL_READ       3
#define KIWI64_SYSCALL_WRITE      4
#define KIWI64_SYSCALL_OPEN       5
#define KIWI64_SYSCALL_CLOSE      6
#define KIWI64_SYSCALL_EXECVE     8
#define KIWI64_SYSCALL_GETPID     9
#define KIWI64_SYSCALL_MMAP       37
#define KIWI64_SYSCALL_MUNMAP     38
#define KIWI64_SYSCALL_IOCTL      20
#define KIWI64_SYSCALL_SPAWN      32
#define KIWI64_SYSCALL_POWER_OFF  35

#define KIWI64_PAGE_SIZE 4096ull
#define KIWI64_USER_BASE 0x0000000000400000ull
#define KIWI64_USER_TOP  0x0000800000000000ull /* first non-canonical half */
#define KIWI64_MMAP_BASE 0x0000004000000000ull

#define KIWI64_KCODE_SEL         0x08u
#define KIWI64_KDATA_SEL         0x10u
#define KIWI64_TSS_SEL           0x18u
#define KIWI64_COMPAT_UCODE_SEL  0x2bu
#define KIWI64_USER_DATA_SEL     0x33u
#define KIWI64_USER64_CODE_SEL   0x3bu

typedef uint64_t kiwi64_addr_t;
typedef uint64_t kiwi64_size_t;
typedef int64_t  kiwi64_ssize_t;
typedef int64_t  kiwi64_off_t;

struct kiwi64_spawn {
    kiwi64_addr_t path;       /* const char * in the caller's address space */
    kiwi64_addr_t argv;       /* char *const * */
    int32_t fd_in, fd_out, fd_err;
    int32_t pgid;
};

struct kiwi64_mmap {
    kiwi64_addr_t addr;
    kiwi64_size_t len;
    int32_t prot, flags, fd;
    uint32_t reserved;
    kiwi64_off_t off;
};

struct kiwi64_syscall_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rsi, rdi, rbp, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};

/* A compat process uses the unmodified i386 int 0x80 ABI.  Its pointers and
 * return state must stay below 4 GiB even though the supervising kernel is
 * 64-bit. */
struct kiwi32_compat_frame {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
    uint32_t vector, error, eip, cs, eflags, esp, ss;
};

_Static_assert(sizeof(kiwi64_addr_t) == 8, "Kiwi64 addresses must be 64-bit");
_Static_assert(sizeof(struct kiwi64_spawn) == 32, "Kiwi64 spawn ABI drift");
_Static_assert(sizeof(struct kiwi64_mmap) == 40, "Kiwi64 mmap ABI drift");
_Static_assert(sizeof(struct kiwi32_compat_frame) == 76, "Kiwi32 trap ABI drift");

#endif
