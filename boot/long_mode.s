.section .text
.code32
.set BASE, 0x10000
.set KERNEL_ENTRY, 0x10400
.set PML4, 0x30000
.set PDPT, 0x31000
.set PAGE_DIRECTORY, 0x32000
.set EFER, 0xc0000080

# Stage two starts in protected mode. The first stage passes the BIOS drive in EAX.
long_mode_setup:
    cli
    cld
    movl %eax, %ebp

    # Check that CPUID exists before looking for the AMD64 long-mode feature.
    pushfl
    popl %eax
    movl %eax, %ecx
    xorl $0x200000, %eax
    pushl %eax
    popfl
    pushfl
    popl %eax
    pushl %ecx
    popfl
    xorl %ecx, %eax
    testl $0x200000, %eax
    jz unsupported_cpu
    movl $0x80000000, %eax
    cpuid
    cmpl $0x80000001, %eax
    jb unsupported_cpu
    movl $0x80000001, %eax
    cpuid
    testl $0x20000000, %edx
    jz unsupported_cpu

    # Enable A20 without asserting the fast reset bit.
    inb $0x92, %al
    andb $0xfe, %al
    orb $2, %al
    outb %al, $0x92

    # Zero three page tables and identity-map the first 2 MiB.
    movl $PML4, %edi
    xorl %eax, %eax
    movl $(3 * 4096 / 4), %ecx
    rep stosl
    movl $(PDPT | 3), PML4
    movl $(PAGE_DIRECTORY | 3), PDPT
    movl $0x83, PAGE_DIRECTORY

    # Long mode requires PAE, a valid CR3, EFER.LME and CR0.PG.
    movl %cr4, %eax
    orl $0x20, %eax
    movl %eax, %cr4
    movl $PML4, %eax
    movl %eax, %cr3
    movl $EFER, %ecx
    rdmsr
    orl $0x100, %eax
    wrmsr
    lgdt (gdt_descriptor - long_mode_setup + BASE)
    movl %cr0, %eax
    orl $0x80000000, %eax
    movl %eax, %cr0
    ljmp $0x08, $(long_mode_entry - long_mode_setup + BASE)

unsupported_cpu:
    movl $(cpu_message - long_mode_setup + BASE), %esi
    movl $0xb8000, %edi
    movb $0x0c, %ah
1:
    lodsb
    testb %al, %al
    jz 2f
    stosw
    jmp 1b
2:
    cli
    hlt
    jmp 2b

.code64
long_mode_entry:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    movl $0x90000, %esp
    movl %ebp, %edi
    movl $KERNEL_ENTRY, %edx
    jmp *%rdx

.balign 8
gdt:
    .quad 0
    .quad 0x00af9a000000ffff
    .quad 0x00cf92000000ffff
gdt_end:
gdt_descriptor:
    .word gdt_end - gdt - 1
    .long gdt - long_mode_setup + BASE
cpu_message:
    .asciz "XuraOS requires an x86-64 CPU."
