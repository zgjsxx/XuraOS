#include "tasks.h"
#include "memory.h"
#include "console.h"

struct worker_result {
    volatile u64 iterations;
    volatile int started;
    int overlap;
    int registers;
    int sleep;
    int memory;
};

static struct worker_result results[2];

static int check_registers(void) {
    u64 passed;
    __asm__ volatile (
        "movabs $0x1122334455667788, %%r12\n\t"
        "movabs $0x7766554433221100, %%r11\n\t"
        "movabs $0x123456789abcdef0, %%r15\n\t"
        "int $0x80\n\t"
        "movabs $0x1122334455667788, %%rax\n\t"
        "cmp %%rax, %%r12\n\t"
        "jne 1f\n\t"
        "movabs $0x7766554433221100, %%rax\n\t"
        "cmp %%rax, %%r11\n\t"
        "jne 1f\n\t"
        "movabs $0x123456789abcdef0, %%rax\n\t"
        "cmp %%rax, %%r15\n\t"
        "jne 1f\n\t"
        "mov $1, %0\n\t"
        "jmp 2f\n"
        "1: xor %0, %0\n"
        "2:"
        : "=&r"(passed) : : "rax", "r11", "r12", "r15", "cc", "memory");
    return (int)passed;
}

static void test_worker(void *argument) {
    unsigned index = (unsigned)(u64)argument;
    struct worker_result *result = &results[index];
    struct worker_result *peer = &results[1 - index];
    volatile u64 local = 0xcafef00d00000000ull + index;
    u8 *buffer = kmalloc(96);
    if (buffer) {
        for (unsigned i = 0; i < 96; i++)
            buffer[i] = (u8)(i + index);
    }
    result->started = 1;
    u64 start = interrupts_ticks();
    /* No yield or sleep in this loop. The peer must get CPU time through
       IRQ0 preemption before the loop ends. */
    while (interrupts_ticks() - start < 30) {
        result->iterations++;
        __asm__ volatile ("pause");
    }
    result->overlap = peer->started && peer->iterations != 0;
    result->registers = check_registers();
    start = interrupts_ticks();
    task_sleep(8);
    result->sleep = interrupts_ticks() - start >= 8;
    result->memory = buffer && local == 0xcafef00d00000000ull + index;
    if (buffer) {
        for (unsigned i = 0; i < 96; i++)
            result->memory &= buffer[i] == (u8)(i + index);
        result->memory &= kfree(buffer);
    }
    /* Returning from a task enters task_exit on its own stack. */
}

static void short_lived_task(void *argument) {
    (void)argument;
}

static int test_capacity(void) {
    u64 ids[TASK_MAX_BACKGROUND];
    u64 flags = irq_save();
    unsigned created = 0;
    for (; created < TASK_MAX_BACKGROUND; created++) {
        ids[created] = task_create("capacity", short_lived_task, 0);
        if (!ids[created])
            break;
    }
    u64 extra = task_create("extra", short_lived_task, 0);
    irq_restore(flags);
    for (unsigned i = 0; i < created; i++) {
        while (task_alive(ids[i]))
            task_sleep(1);
    }
    while (extra && task_alive(extra))
        task_sleep(1);
    u64 reused = task_create("reused", short_lived_task, 0);
    while (reused && task_alive(reused))
        task_sleep(1);
    return created == TASK_MAX_BACKGROUND && !extra && reused != 0;
}

void task_selftest(void) {
    if (task_count() != 1) {
        print("Wait for background tasks to exit before tasktest.\n");
        return;
    }
    u32 before = pmm_free_pages();
    u64 start = interrupts_ticks();
    task_sleep(3);
    int idle_ok = interrupts_ticks() - start >= 3;
    results[0] = (struct worker_result){0};
    results[1] = (struct worker_result){0};
    u64 flags = irq_save();
    u64 first = task_create("test-A", test_worker, (void *)0);
    u64 second = task_create("test-B", test_worker, (void *)1);
    irq_restore(flags);
    while ((first && task_alive(first)) || (second && task_alive(second)))
        task_sleep(2);

    int preemption = first && second && results[0].overlap && results[1].overlap;
    int registers = results[0].registers && results[1].registers;
    int sleep = idle_ok && results[0].sleep && results[1].sleep;
    int memory = results[0].memory && results[1].memory;
    int capacity = test_capacity();
    int cleanup = task_count() == 1 && pmm_free_pages() == before;
    print(preemption ? "Timer preemption: PASS\n" : "Timer preemption: FAIL\n");
    print(registers ? "Register restoration: PASS\n" : "Register restoration: FAIL\n");
    print(sleep ? "Sleep and idle: PASS\n" : "Sleep and idle: FAIL\n");
    print(memory ? "Private stacks and heap: PASS\n" : "Private stacks and heap: FAIL\n");
    print(capacity ? "Task capacity and slot reuse: PASS\n" : "Task capacity and slot reuse: FAIL\n");
    print(cleanup ? "Task exit and stack reclamation: PASS\n" : "Task exit and stack reclamation: FAIL\n");
    print(preemption && registers && sleep && memory && capacity && cleanup
          ? "Task self-test passed.\n" : "Task self-test failed.\n");
}
