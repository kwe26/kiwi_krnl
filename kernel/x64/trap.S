.section .text
.code64
.global x64_interrupt_return
.type x64_interrupt_return,@function
/* No IRQs are enabled at the graphical checkpoint. This default gate only
 * provides a valid interrupt descriptor while per-vector trap stubs are
 * introduced with the scheduler and compatibility process loader. */
x64_interrupt_return:
    iretq
