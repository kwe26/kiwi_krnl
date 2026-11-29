.section .text
.code64
.global x64_interrupt_return
.type x64_interrupt_return,@function
/* No IRQs are enabled at the graphical checkpoint. This default gate only
 * provides a valid interrupt descriptor while per-vector trap stubs are
 * introduced with the scheduler and compatibility process loader. */
x64_interrupt_return:
    iretq

.global x64_enter_compat
.type x64_enter_compat,@function
/* void x64_enter_compat(uint32_t eip, uint32_t esp). */
x64_enter_compat:
    /* Compatibility mode retains DS/ES/FS/GS segmentation.  A simple
     * syscall-only test never touched them, but normal i386 C (including
     * KJS) needs the ring-3 data selector before its first memory access. */
    mov $0x33, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    pushq $0x33
    pushq %rsi
    pushq $0x202
    pushq $0x2b
    pushq %rdi
    iretq

.global x64_compat_int80
.extern x64_console_byte
.extern x64_compat_brk
.extern x64_compat_brk_floor
.extern x64_compat_brk_limit
.type x64_compat_int80,@function
/* The first compat syscall service: write(1, buffer, count) and exit().
 * It is enough to prove that a real loaded ELF can execute and that the
 * existing i386 ABI reaches the x64 kernel. */
x64_compat_int80:
    cmp $4, %eax
    je 1f
    cmp $1, %eax
    je 3f
    cmp $10, %eax
    je 5f
    mov $-38, %eax
    iretq
1:  push %rsi
    push %rdx
    push %rcx
    push %r8
    mov %edx, %r8d
    mov %ecx, %esi
    mov %edx, %ecx
2:  test %ecx, %ecx
    jz 4f
    movb (%rsi), %al
    mov $0x3f8, %dx
    out %al, (%dx)
    /* The C framebuffer helper may clobber all SysV volatile registers;
     * preserve the i386 syscall register state across this mirror call. */
    push %rsi
    push %rdx
    push %rcx
    push %r8
    push %rdi
    movzbl %al, %edi
    call x64_console_byte
    pop %rdi
    pop %r8
    pop %rcx
    pop %rdx
    pop %rsi
    inc %rsi
    dec %ecx
    jmp 2b
4:  mov %r8d, %eax
    pop %r8
    pop %rcx
    pop %rdx
    pop %rsi
    iretq
/* i386 sbrk(increment): the loader already maps its 2 MiB user window. */
5:  push %rcx
    mov x64_compat_brk(%rip), %eax
    mov %eax, %ecx
    add %ebx, %ecx
    jc 6f
    cmp x64_compat_brk_floor(%rip), %ecx
    jb 6f
    cmp x64_compat_brk_limit(%rip), %ecx
    ja 6f
    mov %ecx, x64_compat_brk(%rip)
    pop %rcx
    iretq
6:  mov $-12, %eax
    pop %rcx
    iretq
3:  movb $69, %al
    mov $0x3f8, %dx
    out %al, (%dx)
    push %rdi
    movzbl %al, %edi
    call x64_console_byte
    pop %rdi
    cli
7:  hlt
    jmp 7b

.global x64_compat_fault
.type x64_compat_fault,@function
x64_compat_fault:
    movb $70, %al
    mov $0x3f8, %dx
    out %al, (%dx)
    cli
8:  hlt
    jmp 8b
