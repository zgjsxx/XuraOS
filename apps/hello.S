#include "../kernel/user_abi.h"
.code64
.section .text
    leaq message(%rip), %rdi
    movl $(end - message), %esi
    movl $SYS_WRITE, %eax
    int $USER_CALL_VECTOR
    xorl %edi, %edi
    cmpq %rsi, %rax
    sete %dil
    xorl $1, %edi
    movl $SYS_EXIT, %eax
    int $USER_CALL_VECTOR
message:
    .ascii "Hello from Ring 3!\n"
end:
