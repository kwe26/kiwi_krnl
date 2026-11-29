/*
 * 64-bit Kiwi bootstrap.  A Multiboot v1 loader enters in 32-bit protected
 * mode; build identity-mapped 4-level tables, enable long mode, then enter
 * the x86_64 kernel.  The first 1 GiB is mapped with 2 MiB pages.
 */
#define MB_MAGIC 0x1BADB002
#define MB_FLAGS 0x00000007  /* memory info + requested framebuffer */

.section .multiboot, "a"
.align 4
.long MB_MAGIC
.long MB_FLAGS
.long -(MB_MAGIC + MB_FLAGS)
/* The five address fields occupy their fixed header slots even though the
 * a.out-kludge flag is clear.  GRUB reads video fields after these slots. */
.long 0, 0, 0, 0, 0
/* Multiboot v1 video-mode request. GRUB EFI supplies its GOP framebuffer
 * through the Multiboot info structure; BGA remains the legacy fallback. */
.long 1                         /* linear graphics mode */
.long 1024
.long 768
.long 32

.section .bss
.align 4096
    .global x64_pml4
x64_pml4:
    .skip 4096
    .global x64_pdpt
x64_pdpt:
    .skip 4096
    .global x64_pd
x64_pd:
    .skip 4096
    .global x64_pt_compat
x64_pt_compat:
    .skip 4096
x64_pds_rest:
    .skip 15 * 4096
.align 16
boot_stack:
    .skip 32768
boot_stack_top:

.section .rodata
.align 8
gdt64:
    .quad 0
    .quad 0x00af9a000000ffff       /* 64-bit ring-0 code */
    .quad 0x00af92000000ffff       /* ring-0 data */
gdt64_end:
gdt64_ptr:
    .word gdt64_end - gdt64 - 1
    .long gdt64

.section .text
.code32
.global _start
.type _start,@function
.extern kmain64
_start:
    cli
    mov $boot_stack_top, %esp
    push %ebx

    /* PML4[0] -> PDPT[0..15] -> PDs: 16 x 512 x 2 MiB identity mappings (16 GiB). */
    mov $x64_pdpt, %eax
    or $0x003, %eax
    mov %eax, x64_pml4
    mov $x64_pd, %eax
    or $0x003, %eax
    mov %eax, x64_pdpt

    mov $1, %ebx
10:
    mov %ebx, %eax
    dec %eax
    shl $12, %eax
    add $x64_pds_rest, %eax
    or $0x003, %eax
    mov %eax, x64_pdpt(,%ebx,8)
    inc %ebx
    cmp $16, %ebx
    jne 10b

    /* Fill PD[0] (0..1 GiB) */
    mov $x64_pd, %edi
    xor %ecx, %ecx
1:
    mov %ecx, %eax
    shl $21, %eax
    or $0x083, %eax               /* present | writable | huge page */
    mov %eax, (%edi,%ecx,8)
    movl $0, 4(%edi,%ecx,8)
    inc %ecx
    cmp $512, %ecx
    jne 1b

    /* Fill PD[1..15] (1 GiB..16 GiB) */
    mov $1, %ebx
11:
    mov %ebx, %edi
    dec %edi
    shl $12, %edi
    add $x64_pds_rest, %edi
    xor %ecx, %ecx
12:
    mov %ecx, %eax
    shl $21, %eax
    mov %ebx, %edx
    shl $30, %edx
    or %edx, %eax
    or $0x083, %eax
    mov %eax, (%edi,%ecx,8)
    mov %ebx, %edx
    shr $2, %edx
    mov %edx, 4(%edi,%ecx,8)
    inc %ecx
    cmp $512, %ecx
    jne 12b
    inc %ebx
    cmp $16, %ebx
    jne 11b
    pop %ebx

    lgdt gdt64_ptr
    mov %cr4, %eax
    or $0x20, %eax                /* CR4.PAE */
    mov %eax, %cr4
    mov $x64_pml4, %eax
    mov %eax, %cr3
    mov $0xC0000080, %ecx         /* EFER */
    rdmsr
    or $0x100, %eax               /* EFER.LME */
    wrmsr
    mov %cr0, %eax
    or $0x80000001, %eax          /* paging + protected mode */
    mov %eax, %cr0
    ljmp $0x08, $long_mode_entry

.code64
long_mode_entry:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    xor %ax, %ax
    mov %ax, %fs
    mov %ax, %gs
    lea boot_stack_top(%rip), %rsp
    xor %rbp, %rbp
    mov %ebx, %edi                /* Multiboot information pointer */
    call kmain64
2:
    cli
    hlt
    jmp 2b
