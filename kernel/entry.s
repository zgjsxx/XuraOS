.code64
.section .text
.global _start
.extern kernel_main
.extern __bss_start
.extern __bss_end
_start:
    cld
    movl %edi, %ebx
    xorl %eax, %eax
    leaq __bss_start(%rip), %rdi
    leaq __bss_end(%rip), %rcx
    subq %rdi, %rcx
    rep stosb
    andq $-16, %rsp
    movl %ebx, %edi
    call kernel_main
1:
    cli
    hlt
    jmp 1b
