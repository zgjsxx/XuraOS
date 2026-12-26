.code16
.section .text
.global _start

# The BIOS loads this sector at physical address 0x7c00.
.set BASE, 0x7c00
.set KERNEL_SECTORS, 127
.set EXTENSION_LBA, 128
_start:
    ljmp $0, $(start - _start + BASE)
start:
    cli
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw $BASE, %sp
    sti
    cld
    movb %dl, (drive - _start + BASE)

    # Preserve the whole boot payload at 0x20000 for the installer.
    movw $0x2000, %ax
    movw %ax, %es
    movw $BASE, %si
    xorw %di, %di
    movw $256, %cx
    rep movsw
    movw $1, (sector - _start + BASE)
    movw $0x2020, (destination - _start + BASE)

read_sector:
    cmpb $0x80, (drive - _start + BASE)
    jb read_floppy

    # BIOS extended disk read, used when booting an installed hard disk.
    movw (destination - _start + BASE), %ax
    movw %ax, (dap_segment - _start + BASE)
    movw (sector - _start + BASE), %ax
    movw %ax, (dap_lba - _start + BASE)
    movw $(dap - _start + BASE), %si
    movb (drive - _start + BASE), %dl
    movb $0x42, %ah
    int $0x13
    jmp read_result

read_floppy:
    # El Torito floppy emulation, 80 cylinders, two heads, 18 sectors/track.
    movw (sector - _start + BASE), %ax
    xorw %dx, %dx
    movw $36, %cx
    divw %cx
    movb %al, %ch
    movw %dx, %ax
    xorw %dx, %dx
    movb $18, %bl
    divb %bl
    movb %al, %dh
    movb %ah, %cl
    incb %cl
    movb (drive - _start + BASE), %dl
    movw (destination - _start + BASE), %ax
    movw %ax, %es
    xorw %bx, %bx
    movw $0x0201, %ax
    int $0x13

read_result:
    jc disk_error
    addw $0x20, (destination - _start + BASE)
    incw (sector - _start + BASE)
    # Keep the old note and data sectors 65..127 out of the boot image.
    cmpw $65, (sector - _start + BASE)
    jne check_end
    movw $EXTENSION_LBA, (sector - _start + BASE)
check_end:
    cmpw $(EXTENSION_LBA + KERNEL_SECTORS - 65), (sector - _start + BASE)
    jbe read_sector

    # Copy the second-stage loader and kernel to their execution addresses.
    cli
    movw $0x2020, %ax
    movw %ax, %ds
    movw $0x1000, %ax
    movw %ax, %es
    xorw %si, %si
    xorw %di, %di
    movw $(KERNEL_SECTORS * 256), %cx
    rep movsw
    xorw %ax, %ax
    movw %ax, %ds

    # Query the BIOS memory map while its real-mode interrupt services
    # are still available. The helper is at offset 512 in stage two.
    lcall $0x1000, $0x0200

    lgdt (gdt_descriptor - _start + BASE)
    movl %cr0, %eax
    orl $1, %eax
    movl %eax, %cr0
    ljmp $0x08, $(protected - _start + BASE)

disk_error:
    movw $(error_message - _start + BASE), %si
print_error:
    lodsb
    testb %al, %al
    jz halt
    movw $0x0007, %bx
    movb $0x0e, %ah
    int $0x10
    jmp print_error
halt:
    cli
    hlt
    jmp halt

.code32
protected:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    movl $0x90000, %esp
    movzbl (drive - _start + BASE), %eax
    movl $0x10000, %edx
    jmp *%edx

.align 4
gdt:
    .quad 0x0000000000000000
    .quad 0x00cf9a000000ffff
    .quad 0x00cf92000000ffff
gdt_end:
gdt_descriptor:
    .word gdt_end - gdt - 1
    .long gdt - _start + BASE
drive: .byte 0
sector: .word 0
destination: .word 0
.align 4
dap:
    .byte 16, 0
    .word 1
    .word 0
dap_segment: .word 0
dap_lba: .quad 0
error_message: .asciz "XuraOS boot read error"

.org 440
.ascii "XURAOS01"
.org 510
.word 0xaa55
