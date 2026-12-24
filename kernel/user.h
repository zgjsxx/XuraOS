#ifndef XURA_USER_H
#define XURA_USER_H

#include "interrupts.h"

#include "user_abi.h"

struct user_process {
    u64 root;
    u64 status;
    u64 error;
    u64 address;
    u64 preemptions;
    unsigned fault;
};

void user_init(void);
void user_set_kernel_stack(u64 top);
int user_load(struct user_process *process, struct interrupt_frame *frame, u64 mode, u64 argument);
u64 user_write(u64 root, u64 address, u64 size);
void user_run(void);
void user_selftest(void);

#endif
