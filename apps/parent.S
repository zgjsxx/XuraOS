#include "../kernel/user_abi.h"
.code64
.section .text
    /* Both children receive private address spaces. Wait in reverse order. */
    leaq hello(%rip), %rdi
    movl $(hello_end - hello), %esi
    movl $SYS_SPAWN, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jle failed
    movq %rax, %r12
    leaq pid(%rip), %rdi
    movl $(pid_end - pid), %esi
    movl $SYS_SPAWN, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jle failed
    movq %rax, %r13
    subq $32, %rsp
    movq %r13, %rdi
    call wait_child
    movq %r12, %rdi
    call wait_child
    leaq message(%rip), %rdi
    movl $(message_end - message), %esi
    movl $SYS_WRITE, %eax
    int $USER_CALL_VECTOR
    xorl %edi, %edi
    jmp exit
wait_child:
    leaq 8(%rsp), %rsi
    movl $SYS_WAIT, %eax
    int $USER_CALL_VECTOR
    cmpq %rdi, %rax
    jne failed
    cmpq $0, (%rsi)
    jne failed
    cmpq $-1, 8(%rsi)
    jne failed
    ret
failed:
    movl $1, %edi
exit:
    movl $SYS_EXIT, %eax
    int $USER_CALL_VECTOR
    ud2
hello: .ascii "/hello.elf"
hello_end:
pid: .ascii "/pid.elf"
pid_end:
message: .ascii "Both children exited successfully.\n"
message_end:
