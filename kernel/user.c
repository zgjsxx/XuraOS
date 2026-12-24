#include "user.h"
#include "tasks.h"
#include "memory.h"
#include "console.h"

struct tss {
    u32 reserved;
    u64 rsp[3];
    u64 reserved2;
    u64 ist[7];
    u64 reserved3;
    u16 reserved4;
    u16 io_base;
} __attribute__((packed));

_Static_assert(sizeof(struct tss) == 104, "Invalid 64-bit TSS");
_Static_assert(sizeof(struct interrupt_frame) == 176, "Invalid interrupt frame");

static struct tss tss;
static u64 gdt[7] = {
    0, 0x00af9a000000ffffull, 0x00cf92000000ffffull,
    0x00affa000000ffffull, 0x00cff2000000ffffull, 0, 0
};

void user_init(void) {
    user_space_init();
    /* No I/O bitmap: user-mode port instructions must fault. */
    tss.io_base = sizeof(tss);
    u64 base = (u64)&tss;
    gdt[5] = (sizeof(tss) - 1) | ((base & 0xffffff) << 16) |
             (0x89ull << 40) | ((base & 0xff000000) << 32);
    gdt[6] = base >> 32;
    const struct {
        u16 limit;
        u64 base;
    } __attribute__((packed)) descriptor = {sizeof(gdt) - 1, (u64)gdt};
    __asm__ volatile ("lgdt %0; ltr %%ax" : : "m"(descriptor), "a"(0x28) : "memory");
}

void user_set_kernel_stack(u64 top) {
    tss.rsp[0] = top;
}

extern const u8 user_image[], user_image_end[];

int user_load(struct user_process *process, struct interrupt_frame *frame, u64 mode, u64 argument) {
    *process = (struct user_process){.fault = ~0u};
    process->root = user_space_create(user_image, (u64)user_image_end - (u64)user_image);
    if (!process->root)
        return 0;
    frame->cs = USER_CS;
    frame->ss = USER_SS;
    frame->rip = USER_BASE;
    frame->rsp = USER_STACK_TOP;
    frame->rdi = mode;
    frame->rsi = argument;
    return 1;
}

u64 user_write(u64 root, u64 address, u64 size) {
    u8 buffer[129];
    if (size > sizeof(buffer) - 1 || !user_copy_from(root, buffer, address, size))
        return (u64)-1;
    for (u64 i = 0; i < size; i++) {
        if (buffer[i] != '\n' && (buffer[i] < 32 || buffer[i] > 126))
            return (u64)-1;
    }
    buffer[size] = 0;
    print((const char *)buffer);
    return size;
}

static void wait_for(u64 id) {
    while (task_alive(id))
        task_sleep(1);
}

void user_run(void) {
    struct user_process process;
    u64 id = task_create_user(&process, USER_HELLO, 0);
    if (!id) {
        print("Unable to create user process.\n");
        return;
    }
    wait_for(id);
    print("User PID ");
    print_number(id);
    if (process.fault != ~0u) {
        print(" terminated by exception #");
        print_number(process.fault);
    } else {
        print(" exited with status ");
        print_number(process.status);
    }
    print(".\n");
}

static int test_isolation(void) {
    struct user_process first, second;
    u64 flags = irq_save();
    u64 a = task_create_user(&first, USER_ISOLATION, 0);
    u64 b = task_create_user(&second, USER_ISOLATION, 0);
    irq_restore(flags);
    wait_for(a);
    wait_for(b);
    return a && b && first.root != second.root &&
           first.fault == ~0u && second.fault == ~0u &&
           first.preemptions && second.preemptions &&
           first.status == a && second.status == b;
}

static int test_fault(u64 mode, unsigned vector, u64 address, u64 error) {
    struct user_process process;
    u64 id = task_create_user(&process, mode, address);
    if (!id)
        return 0;
    wait_for(id);
    return process.fault == vector && (vector != 14 ||
           (process.address == address && process.error == error));
}

void user_selftest(void) {
    if (task_count() != 1) {
        print("Wait for background tasks to exit before usertest.\n");
        return;
    }
    u32 before = pmm_free_pages();
    int isolation = test_isolation();
    struct user_process calls;
    u64 id = task_create_user(&calls, USER_POINTERS, 0);
    wait_for(id);
    int pointers = id && calls.fault == ~0u && calls.status == 0;
    struct user_process allocation;
    id = task_create_user(&allocation, USER_PAGES, 0);
    wait_for(id);
    int pages = id && allocation.fault == ~0u && allocation.status == 0;
    int kernel = test_fault(USER_READ_PROBE, 14, 0x10400, 5);
    int protection = test_fault(USER_WRITE_PROBE, 14, USER_BASE, 7) &&
                     test_fault(USER_WRITE_PROBE, 14, USER_BASE + 2 * PAGE_SIZE, 6);
    int nx = !user_nx_enabled() || test_fault(USER_EXECUTE_PROBE, 14, USER_BASE + PAGE_SIZE, 21);
    int privileged = test_fault(USER_CLI, 13, 0, 0) && test_fault(USER_KERNEL_GATE, 13, 0, 0);
    int cleanup = task_count() == 1 && pmm_free_pages() == before;
    print(isolation ? "Ring 3 and private address spaces: PASS\n" : "Ring 3 and private address spaces: FAIL\n");
    print(pointers ? "System calls and pointer checks: PASS\n" : "System calls and pointer checks: FAIL\n");
    print(pages ? "User page allocation and release: PASS\n" : "User page allocation and release: FAIL\n");
    print(kernel ? "Kernel memory protection: PASS\n" : "Kernel memory protection: FAIL\n");
    print(protection ? "Read-only code and stack guard: PASS\n" : "Read-only code and stack guard: FAIL\n");
    if (!user_nx_enabled())
        print("Non-executable user data: SKIP\n");
    else
        print(nx ? "Non-executable user data: PASS\n" : "Non-executable user data: FAIL\n");
    print(privileged ? "Privileged instructions and gates: PASS\n" : "Privileged instructions and gates: FAIL\n");
    print(cleanup ? "Process cleanup: PASS\n" : "Process cleanup: FAIL\n");
    print(isolation && pointers && pages && kernel && protection && nx && privileged && cleanup
          ? "User self-test passed.\n" : "User self-test failed.\n");
}
