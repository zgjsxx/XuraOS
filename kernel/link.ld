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
    ASSERT(. <= 0x20000, "Kernel image overlaps the preserved boot payload")
    /* Keep zero-initialized data above the bootstrap page tables. */
    .bss 0x72000 : {
        __bss_start = .;
        *(.bss*) *(COMMON)
        __bss_end = .;
    }
    ASSERT(__bss_end <= 0x80000, "Kernel BSS overlaps the boot stack reserve")
    /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) *(.drectve*) }
}
