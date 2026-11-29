/*
 * 64-bit Kiwi bootstrap.  A Multiboot v1 loader enters in 32-bit protected
 * mode; build identity-mapped 4-level tables, enable long mode, then enter
 * the x86_64 kernel.  The first 1 GiB is mapped with 2 MiB pages.
 */
#define MB_MAGIC 0x1BADB002
#define MB_FLAGS 0x00000003

.section .multiboot, "a"
.align 4
.long MB_MAGIC
.long MB_FLAGS
.long -(MB_MAGIC + MB_FLAGS)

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
    .global x64_pd_high
x64_pd_high:
    .skip 4096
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

    /* PML4[0] -> PDPT[0] -> PD: 512 x 2 MiB identity mappings. */
    mov $x64_pdpt, %eax
    or $0x003, %eax
    mov %eax, x64_pml4
    mov $x64_pd, %eax
    or $0x003, %eax
    mov %eax, x64_pdpt
    mov $x64_pd_high, %eax
    or $0x003, %eax
    mov %eax, x64_pdpt+24              /* PDPT[3]: 3 GiB..4 GiB MMIO/LFB */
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
    mov $x64_pd_high, %edi
    xor %ecx, %ecx
3:
    mov %ecx, %eax
    shl $21, %eax
    add $0xc0000000, %eax
    or $0x083, %eax
    mov %eax, (%edi,%ecx,8)
    movl $0, 4(%edi,%ecx,8)
    inc %ecx
    cmp $512, %ecx
    jne 3b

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
