# Linux i386 fork + waitpid + write smoke test.
.section .note.GNU-stack,"",@progbits
.global _start
.text
_start:
    movl $2, %eax              # __NR_fork
    int $0x80
    testl %eax, %eax
    jnz parent
    movl $4, %eax              # child: write
    movl $1, %ebx
    movl $child_msg, %ecx
    movl $child_end-child_msg, %edx
    int $0x80
    movl $1, %eax              # child: exit(7)
    movl $7, %ebx
    int $0x80
parent:
    subl $4, %esp              # int status
    movl $7, %eax              # __NR_waitpid(-1,&status,0)
    movl $-1, %ebx
    movl %esp, %ecx
    xorl %edx, %edx
    int $0x80
    addl $4, %esp
    movl $4, %eax              # parent: write
    movl $1, %ebx
    movl $parent_msg, %ecx
    movl $parent_end-parent_msg, %edx
    int $0x80
    movl $1, %eax
    xorl %ebx, %ebx
    int $0x80
.section .rodata
child_msg: .ascii "Linux child ran\n"
child_end:
parent_msg: .ascii "Linux parent waited\n"
parent_end:
