ENTRY(_start)

SECTIONS
{
    . = 0x100000;
    kernel_start = .;

    .text : {
        *(.multiboot)
        *(.text .text.*)
    }
    kernel_text_end = .;
    .rodata ALIGN(4096) : { *(.rodata .rodata.*) }
    .data ALIGN(4096) : { *(.data .data.*) }
    /* symbol table for panic stack traces; generated after a first link,
       placed after .data so code and data addresses do not move */
    .ksyms ALIGN(4) : { *(.ksyms) }
    .bss ALIGN(4096) : {
        *(COMMON)
        *(.bss .bss.*)
    }
    . = ALIGN(4096);
    kernel_end = .;

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
