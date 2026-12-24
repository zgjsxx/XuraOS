.code64
.section .text
.extern interrupt_dispatch
.global interrupt_stub_table

# The CPU pushes an error code for certain exceptions. Supply a zero for
# every other vector, so the C handler always sees the same stack layout.
.altmacro
.macro interrupt_stub vector
interrupt_stub_\vector:
    .if (\vector != 8) && (\vector != 10) && (\vector != 11) && (\vector != 12) && (\vector != 13) && (\vector != 14) && (\vector != 17) && (\vector != 21) && (\vector != 29) && (\vector != 30)
        pushq $0
    .endif
    pushq $\vector
    jmp interrupt_common
.endm

.set vector, 0
.rept 256
    interrupt_stub %vector
    .set vector, vector + 1
.endr

interrupt_common:
    cld
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    # SysV AMD64: pass the saved frame in RDI, align the stack for C.
    # R12 is callee-saved and the interrupted value is already on the stack.
    movq %rsp, %rdi
    movq %rsp, %r12
    andq $-16, %rsp
    call interrupt_dispatch
    movq %r12, %rsp

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
    addq $16, %rsp      # discard the vector and error code
    iretq

.macro interrupt_address vector
    .quad interrupt_stub_\vector
.endm

.balign 8
interrupt_stub_table:
.set vector, 0
.rept 256
    interrupt_address %vector
    .set vector, vector + 1
.endr
