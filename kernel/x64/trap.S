.section .text
.code64
.global x64_interrupt_return
.type x64_interrupt_return,@function
x64_interrupt_return:
    iretq

.global x64_enter_compat
.type x64_enter_compat,@function
x64_enter_compat:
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
.extern x64_compat_syscall
.type x64_compat_int80,@function
/* Translate the unmodified i386 register ABI into the x64 C dispatcher.
 * Every i386 general-purpose register except eax (the return value) is
 * restored before iretq. */
x64_compat_int80:
    push %rdi
    push %rsi
    push %rdx
    push %rcx
    push %r8
    push %r9
    push %r10
    push %r11
    mov %esi, %r8d
    mov %eax, %edi
    mov %ebx, %esi
    mov %ecx, %r9d
    mov %edx, %ecx
    mov %r9d, %edx
    call x64_compat_syscall
    pop %r11
    pop %r10
    pop %r9
    pop %r8
    pop %rcx
    pop %rdx
    pop %rsi
    pop %rdi
    iretq

.global x64_compat_fault
.extern x64_sod64_panic
.type x64_compat_fault,@function
x64_compat_fault:
    mov $13, %rdi
    mov (%rsp), %rsi
    mov %cr2, %rdx
    call x64_sod64_panic
    cli
1:  hlt
    jmp 1b

.global x64_fault_vec14
.type x64_fault_vec14,@function
x64_fault_vec14:
    mov $14, %rdi
    mov 8(%rsp), %rsi
    mov %cr2, %rdx
    call x64_sod64_panic
    cli
2:  hlt
    jmp 2b

.global x64_run_compat_child
.type x64_run_compat_child,@function
x64_run_compat_child:
    push %rbx
    push %rbp
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp, (%rdx)
    mov %rsp, (%rcx)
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

.global x64_leave_compat_child
.type x64_leave_compat_child,@function
x64_leave_compat_child:
    mov %rdi, %rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbp
    pop %rbx
    ret
