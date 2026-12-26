#include "user_abi.h"

.code64
.section .text
.global user_image, user_image_end

/* This position-independent image is copied into a private user code page. */
/* RDI selects the demo or a test, RSI holds the optional probe address. */
user_image:
    movw %cs, %ax
    cmpw $USER_CS, %ax
    jne failed
    cmpq $USER_ISOLATION, %rdi
    je isolation
    cmpq $USER_POINTERS, %rdi
    je pointers
    cmpq $USER_READ_PROBE, %rdi
    je read_probe
    cmpq $USER_WRITE_PROBE, %rdi
    je write_probe
    cmpq $USER_CLI, %rdi
    je privileged
    cmpq $USER_KERNEL_GATE, %rdi
    je kernel_gate
    cmpq $USER_PAGES, %rdi
    je pages
    cmpq $USER_EXECUTE_PROBE, %rdi
    je execute_probe
    cmpq $USER_PROCESS_PROBE, %rdi
    je process_probe
    jmp failed

isolation:
    movl $SYS_GETPID, %eax
    int $USER_CALL_VECTOR
    movabsq $(USER_BASE + 0x1000), %rbx
    movq %rax, (%rbx)
    pushq %rax
    /* Stay runnable through multiple PIT interrupts without yielding. */
    movl $SYS_TICKS, %eax
    int $USER_CALL_VECTOR
    movq %rax, %r12
1:
    movl $SYS_TICKS, %eax
    int $USER_CALL_VECTOR
    subq %r12, %rax
    cmpq $12, %rax
    jb 1b
    movl $SYS_YIELD, %eax
    int $USER_CALL_VECTOR
    movl $SYS_SLEEP, %eax
    movl $8, %edi
    int $USER_CALL_VECTOR
    popq %rdi
    cmpq (%rbx), %rdi
    jne failed
    jmp exit

/* All invalid writes must return -1 without printing a partial buffer. */
.macro reject_write address, size
    movabsq $\address, %rdi
    movabsq $\size, %rsi
    movl $SYS_WRITE, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
.endm
pointers:
    reject_write 0x10400, 1
    reject_write (USER_BASE+0x1fff), 2
    reject_write (USER_BASE+0x3000), 129
    reject_write (USER_BASE+0x3000), 0xffffffffffffffff
    reject_write 0xffffffffffffffff, 2
    movl $99, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    xorl %edi, %edi
    jmp exit

pages:
    movl $SYS_ALLOC_PAGE, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jz failed
    movq %rax, %rbx
    cmpq $0, (%rbx)
    jne failed
    movq $123, (%rbx)
    movq %rbx, %rdi
    movl $SYS_FREE_PAGE, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jne failed
    movl $SYS_FREE_PAGE, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    movl $SYS_WRITE, %eax
    movl $1, %esi
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    movl $SYS_ALLOC_PAGE, %eax
    int $USER_CALL_VECTOR
    cmpq %rbx, %rax
    jne failed
    cmpq $0, (%rbx)
    jne failed
    /* Fill the remaining slots and leave them to the process exit path. */
    movl $(USER_HEAP_PAGES - 1), %ecx
1:
    movl $SYS_ALLOC_PAGE, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jz failed
    loop 1b
    movl $SYS_ALLOC_PAGE, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jne failed
    movabsq $(USER_BASE + 0x3000), %rdi
    movl $SYS_FREE_PAGE, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    xorl %edi, %edi
    jmp exit
execute_probe:
    movb $0xc3, (%rsi)
    call *%rsi
    jmp failed
read_probe:
    movb (%rsi), %al
    jmp failed
write_probe:
    movb $1, (%rsi)
    jmp failed
privileged:
    cli
    jmp failed
kernel_gate:
    int $0x80
    jmp failed

/* Exercise the real user ABI, including invalid pointers that must not
   consume a child's status. RSI selects normal waiting or orphaning. */
process_probe:
    movq %rsi, %r14
    movabsq $0x10400, %rdi
    movl $10, %esi
    movl $SYS_SPAWN, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    leaq child_path(%rip), %rdi
    movl $(SPAWN_PATH_MAX + 1), %esi
    movl $SYS_SPAWN, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    movl $(child_end - child_path), %esi
    movl $SYS_SPAWN, %eax
    int $USER_CALL_VECTOR
    testq %rax, %rax
    jle failed
    movq %rax, %r12
    testq %r14, %r14
    jnz probe_done
    movl $SYS_GETPID, %eax
    int $USER_CALL_VECTOR
    movq %rax, %rdi
    subq $32, %rsp
    movq %rsp, %rsi
    call reject_wait
    movq %r12, %rdi
    movabsq $USER_BASE, %rsi
    call reject_wait
    movabsq $(USER_BASE + 0x1ff0), %rsi
    call reject_wait
    movabsq $0x10400, %rsi
    call reject_wait
    movq %rsp, %rsi
    movl $SYS_WAIT, %eax
    int $USER_CALL_VECTOR
    cmpq %r12, %rax
    jne failed
    cmpq $0, (%rsi)
    jne failed
    cmpq $-1, 8(%rsi)
    jne failed
    call reject_wait
probe_done:
    xorl %edi, %edi
    jmp exit
reject_wait:
    movl $SYS_WAIT, %eax
    int $USER_CALL_VECTOR
    cmpq $-1, %rax
    jne failed
    ret
child_path: .ascii "/hello.elf"
child_end:
failed:
    movq $-1, %rdi
exit:
    movl $SYS_EXIT, %eax
    int $USER_CALL_VECTOR
    ud2
user_image_end:
