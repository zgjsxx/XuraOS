#include "../kernel/user_abi.h"
.code64
.section .text
    movl $SYS_GETPID, %eax
    int $USER_CALL_VECTOR
    movabsq $(USER_BASE + 0x1000), %rbx
    cmpq $0, (%rbx)
    jne failed
    leaq 32(%rbx), %rdi
    movb $10, (%rdi)
    movl $10, %ecx
digits:
    xorl %edx, %edx
    divq %rcx
    addb $48, %dl
    decq %rdi
    movb %dl, (%rdi)
    testq %rax, %rax
    jnz digits
    leaq 33(%rbx), %rsi
    subq %rdi, %rsi
    movl $SYS_WRITE, %eax
    int $USER_CALL_VECTOR
    cmpq %rsi, %rax
    jne failed
    xorl %edi, %edi
    jmp exit
failed:
    movl $1, %edi
exit:
    movl $SYS_EXIT, %eax
    int $USER_CALL_VECTOR
