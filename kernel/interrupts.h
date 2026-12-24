#ifndef XURA_INTERRUPTS_H
#define XURA_INTERRUPTS_H

#include "types.h"

#define TIMER_HZ 100u

/* Matches interrupt_common and the 64-bit hardware return frame. */
struct interrupt_frame {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rdi, rsi, rbp, rdx, rcx, rbx, rax;
    u64 vector, error, rip, cs, rflags, rsp, ss;
};

static inline u64 irq_save(void) {
    u64 flags;
    __asm__ volatile ("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void irq_restore(u64 flags) {
    if (flags & (1ull << 9))
        __asm__ volatile ("sti" : : : "memory");
    else
        __asm__ volatile ("" : : : "memory");
}

void interrupts_init(void);
u64 interrupts_ticks(void);
u64 interrupts_keyboard_count(void);
int interrupts_keyboard_active(void);
int interrupts_keyboard_read(void);

#endif
