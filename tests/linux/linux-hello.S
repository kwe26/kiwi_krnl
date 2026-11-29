# Simple Linux i386 ELF test: write(1,msg,len); exit(0).
.section .note.GNU-stack,"",@progbits
.global _start
.text
_start:
    movl $4, %eax              # Linux __NR_write
    movl $1, %ebx
    movl $message, %ecx
    movl $message_end-message, %edx
    int $0x80
    movl $1, %eax              # Linux __NR_exit
    xorl %ebx, %ebx
    int $0x80
.section .rodata
message: .ascii "hello from Linux i386\n"
message_end:
