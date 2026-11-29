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
/* void x64_enter_compat(void): enter the fixed low 32-bit smoke task. */
x64_enter_compat:
    pushq $0x33
    pushq $0x00402000
    pushq $0x202
    pushq $0x2b
    pushq $0x00400000
    iretq

.global x64_compat_int80
.type x64_compat_int80,@function
/* Reaching this gate proves a ring-3 compat task used int $0x80 and switched
 * to the 64-bit TSS rsp0 stack. Halt so the serial marker is emitted once. */
x64_compat_int80:
    mov $0x3f8, %dx
    mov $'C', %al
    out %al, (%dx)
    cli
1:  hlt
    jmp 1b
