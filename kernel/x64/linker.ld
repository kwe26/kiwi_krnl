ENTRY(_start)

SECTIONS
{
    . = 0x100000;
    kernel64_start = .;

    .text : {
        *(.multiboot)
        *(.text .text.*)
    }
    .rodata ALIGN(4096) : { *(.rodata .rodata.*) }
    .data ALIGN(4096) : { *(.data .data.*) }
    .bss ALIGN(4096) : { *(COMMON) *(.bss .bss.*) }
    kernel64_end = ALIGN(4096);

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
