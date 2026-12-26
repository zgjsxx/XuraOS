#include "../kernel/user_abi.h"
.code64
.section .text.startup
.global _start
.extern main
_start:
    xor %ebp, %ebp
    call main
    mov %eax, %edi
    mov $SYS_EXIT, %eax
    int $USER_CALL_VECTOR
1:
    hlt
    jmp 1b
