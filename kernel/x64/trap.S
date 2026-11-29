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
    pushq $0x33
    pushq %rsi
    pushq $0x202
    pushq $0x2b
    pushq %rdi
    iretq

.global x64_compat_int80
.type x64_compat_int80,@function
/* The first compat syscall service: write(1, buffer, count) and exit().
 * It is enough to prove that a real loaded ELF can execute and that the
 * existing i386 ABI reaches the x64 kernel. */
x64_compat_int80:
    cmp $4, %eax
    je 1f
    cmp $1, %eax
    je 3f
    mov $-38, %eax
    iretq
1:  mov %edx, %r8d
    mov %ecx, %esi
    mov %edx, %ecx
2:  test %ecx, %ecx
    jz 4f
    movb (%rsi), %al
    mov $0x3f8, %dx
    out %al, (%dx)
    inc %rsi
    dec %ecx
    jmp 2b
4:  mov %r8d, %eax
    iretq
3:  movb $69, %al
    mov $0x3f8, %dx
    out %al, (%dx)
    cli
5:  hlt
    jmp 5b
