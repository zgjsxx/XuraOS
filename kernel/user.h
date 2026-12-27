#ifndef XURA_USER_H
#define XURA_USER_H

#include "interrupts.h"

#include "user_abi.h"

/* SYS_WAIT copies these four words to the parent. Never expose kernel
   pointers, physical addresses of page tables, or scheduler state. */
struct wait_result {
    u64 status;
    u64 fault;
    u64 error;
    u64 address;
};

struct user_process {
    u64 root;
    struct wait_result result;
    u64 preemptions;
};

#define USER_EXEC_VECTOR_MAX 8
#define USER_EXEC_STRING_MAX 64
struct user_exec_info {
    unsigned argc, envc;
    char args[USER_EXEC_VECTOR_MAX][USER_EXEC_STRING_MAX];
    char env[USER_EXEC_VECTOR_MAX][USER_EXEC_STRING_MAX];
};

void user_init(void);
void user_set_kernel_stack(u64 top);
int user_load(struct user_process *process, struct interrupt_frame *frame, u64 mode, u64 argument);
u64 user_write(u64 root, u64 address, u64 size);
u64 user_spawn(u64 root, u64 address, u64 size);
int user_exec(struct user_process *process, struct interrupt_frame *frame,
              const char *path, const struct user_exec_info *info);
void user_run(const char *path);
void user_selftest(void);
void process_selftest(void);

#endif
