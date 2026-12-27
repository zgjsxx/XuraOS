ENTRY(_start)
SECTIONS
{
    . = 0x8000000000;
    .text : { *(.text.startup*) *(.text*) }
    .rodata : { *(.rodata*) *(.rdata*) }
    .data : { *(.data*) }
    . = ALIGN(0x1000);
    .bss : { *(.bss*) *(COMMON) }
    /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) }
}
