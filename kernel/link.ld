ENTRY(_start)
SECTIONS
{
    . = 0x10400;
    .text : {
        entry.o(.text)
        *(.text*)
    }
    .rodata : { *(.rodata*) *(.rdata*) }
    .data : { *(.data*) }
    .bss : {
        __bss_start = .;
        *(.bss*) *(COMMON)
        __bss_end = .;
    }
    ASSERT(__bss_end <= 0x20000, "Kernel overlaps the preserved boot payload")
    /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) *(.drectve*) }
}
