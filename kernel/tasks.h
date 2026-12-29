#ifndef XURA_TASKS_H
#define XURA_TASKS_H

#include "interrupts.h"
#include "user.h"

#define TASK_YIELD_VECTOR 0x80
#define TASK_QUANTUM 5u
#define TASK_MAX_BACKGROUND 14u

void tasks_init(void);
u64 task_create(const char *name, void (*entry)(void *), void *argument);
u64 task_create_user(u64 mode, u64 argument);
int task_wait_user(u64 id, struct user_process *result);
int task_wait_user_poll(u64 id, struct user_process *result);
struct interrupt_frame *task_user_interrupt(struct interrupt_frame *frame);
int task_console_interrupt(void);
void task_yield(void);
void task_sleep(u64 ticks);
void task_exit(void) __attribute__((noreturn));
int task_alive(u64 id);
unsigned task_count(void);
struct interrupt_frame *task_on_tick(struct interrupt_frame *frame, u64 now);
struct interrupt_frame *task_on_yield(struct interrupt_frame *frame);
void task_list(void);
void task_spawn_demo(void);
void task_selftest(void);

#endif
