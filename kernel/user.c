#include "user.h"
#include "tasks.h"
#include "memory.h"
#include "console.h"
#include "fs.h"
#include "disk.h"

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
static u8 *program_file;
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
    *process = (struct user_process){.result.fault = WAIT_NO_FAULT};
    const struct executable probe = {
        .segments = {{.data = user_image, .address = USER_BASE,
                      .filesz = (u64)user_image_end - (u64)user_image,
                      .memsz = (u64)user_image_end - (u64)user_image,
                      .flags = 5}},
        .count = 1, .entry = USER_BASE
    };
    const struct executable *image = mode == USER_ELF ? (const struct executable *)argument : &probe;
    process->root = user_space_create(image);
    if (!process->root)
        return 0;
    frame->cs = USER_CS;
    frame->ss = USER_SS;
    frame->rip = image->entry;
    /* Leave an initial word inside the mapped stack. Some compiler-generated
       epilogues inspect the current top before their first call. */
    frame->rsp = USER_STACK_TOP - 8;
    frame->rdi = mode;
    frame->rsi = mode == USER_ELF ? 0 : argument;
    return 1;
}

u64 user_write(u64 root, u64 address, u64 size) {
    u8 buffer[129];
    if (size > sizeof(buffer) - 1 || !user_copy_from(root, buffer, address, size))
        return (u64)-1;
    for (u64 i = 0; i < size; i++) {
        if (buffer[i] != '\n' && buffer[i] != '\b' &&
            (buffer[i] < 32 || buffer[i] > 126))
            return (u64)-1;
    }
    buffer[size] = 0;
    print((const char *)buffer);
    return size;
}

static u64 load_program(const char *path, int report) {
    if (!program_file)
        program_file = kmalloc(FS_FILE_SIZE);
    if (!program_file)
        return 0;
    if (!disk_try_lock())
        return 0;
    int size = fs_read_program(path, program_file, report);
    struct executable image;
    u64 id = 0;
    if (size >= 0) {
        if (elf_parse(program_file, (u64)size, &image)) {
            id = task_create_user(USER_ELF, (u64)&image);
            if (!id && report)
                print("Unable to create user process.\n");
        } else if (report)
            print("Invalid or unsupported ELF64 executable.\n");
    }
    disk_unlock();
    return id;
}

u64 user_spawn(u64 root, u64 address, u64 size) {
    char path[SPAWN_PATH_MAX + 1];
    if (!size || size > SPAWN_PATH_MAX || !user_copy_from(root, (u8 *)path, address, size))
        return (u64)-1;
    for (u64 i = 0; i < size; i++) {
        if (!path[i])
            return (u64)-1;
    }
    path[size] = 0;
    u64 id = load_program(path, 0);
    return id ? id : (u64)-1;
}

static int prepare_user_stack(u64 root, const struct user_exec_info *info,
                              u64 *stack, u64 *argv_address, u64 *env_address) {
    u64 cursor = USER_STACK_TOP;
    u64 argv[USER_EXEC_VECTOR_MAX], env[USER_EXEC_VECTOR_MAX];
    for (unsigned i = info->envc; i; i--) {
        unsigned index = i - 1;
        unsigned length = 0;
        while (info->env[index][length])
            length++;
        cursor -= length + 1;
        if (!user_copy_to(root, cursor, (const u8 *)info->env[index], length + 1))
            return 0;
        env[index] = cursor;
    }
    for (unsigned i = info->argc; i; i--) {
        unsigned index = i - 1;
        unsigned length = 0;
        while (info->args[index][length])
            length++;
        cursor -= length + 1;
        if (!user_copy_to(root, cursor, (const u8 *)info->args[index], length + 1))
            return 0;
        argv[index] = cursor;
    }
    cursor &= ~7ull;
    *env_address = cursor - (info->envc + 1) * sizeof(u64);
    *argv_address = *env_address - (info->argc + 1) * sizeof(u64);
    u64 zero = 0;
    for (unsigned i = 0; i < info->envc; i++)
        if (!user_copy_to(root, *env_address + i * sizeof(u64),
                          (const u8 *)&env[i], sizeof(u64)))
            return 0;
    if (!user_copy_to(root, *env_address + info->envc * sizeof(u64),
                      (const u8 *)&zero, sizeof(zero)))
        return 0;
    for (unsigned i = 0; i < info->argc; i++)
        if (!user_copy_to(root, *argv_address + i * sizeof(u64),
                          (const u8 *)&argv[i], sizeof(u64)))
            return 0;
    if (!user_copy_to(root, *argv_address + info->argc * sizeof(u64),
                      (const u8 *)&zero, sizeof(zero)))
        return 0;
    *stack = *argv_address;
    return 1;
}

int user_exec(struct user_process *process, struct interrupt_frame *frame,
              const char *path, const struct user_exec_info *info) {
    if (!program_file)
        program_file = kmalloc(FS_FILE_SIZE);
    if (!program_file || !disk_try_lock())
        return 0;
    int size = fs_read_program(path, program_file, 0);
    struct executable image;
    u64 root = 0;
    if (size >= 0 && elf_parse(program_file, (u64)size, &image))
        root = user_space_create(&image);
    if (!root) {
        disk_unlock();
        return 0;
    }
    u64 stack, argv_address, env_address;
    if (!prepare_user_stack(root, info, &stack, &argv_address, &env_address)) {
        user_space_destroy(root);
        disk_unlock();
        return 0;
    }
    u64 old_root = process->root;
    process->root = root;
    frame->cs = USER_CS;
    frame->ss = USER_SS;
    frame->rip = image.entry;
    frame->rsp = stack;
    frame->rdi = info->argc;
    frame->rsi = argv_address;
    frame->rdx = env_address;
    user_space_destroy(old_root);
    disk_unlock();
    return 1;
}

void user_run(const char *path) {
    struct user_process process;
    u64 id = load_program(path, 1);
    if (!id || !task_wait_user(id, &process))
        return;
    print("User PID ");
    print_number(id);
    if (process.result.fault != WAIT_NO_FAULT) {
        print(" terminated by exception #");
        print_number(process.result.fault);
        if (process.result.fault == 14) {
            print(" CR2=");
            print_hex(process.result.address);
            print(" error=");
            print_hex(process.result.error);
        }
    } else {
        print(" exited with status ");
        print_number(process.result.status);
    }
    print(".\n");
}

static int test_isolation(void) {
    struct user_process first, second;
    u64 flags = irq_save();
    u64 a = task_create_user(USER_ISOLATION, 0);
    u64 b = task_create_user(USER_ISOLATION, 0);
    irq_restore(flags);
    int first_ok = task_wait_user(a, &first);
    int second_ok = task_wait_user(b, &second);
    return first_ok && second_ok &&
           first.result.fault == WAIT_NO_FAULT && second.result.fault == WAIT_NO_FAULT &&
           first.preemptions && second.preemptions &&
           first.result.status == a && second.result.status == b;
}

static int test_fault(u64 mode, unsigned vector, u64 address, u64 error) {
    struct user_process process;
    u64 id = task_create_user(mode, address);
    if (!task_wait_user(id, &process))
        return 0;
    return process.result.fault == vector && (vector != 14 ||
           (process.result.address == address && process.result.error == error));
}

void user_selftest(void) {
    if (task_count() != 1) {
        print("Wait for background tasks to exit before usertest.\n");
        return;
    }
    u32 before = pmm_free_pages();
    int isolation = test_isolation();
    struct user_process calls;
    u64 id = task_create_user(USER_POINTERS, 0);
    int pointers = task_wait_user(id, &calls) && calls.result.fault == WAIT_NO_FAULT && !calls.result.status;
    struct user_process allocation;
    id = task_create_user(USER_PAGES, 0);
    int pages = task_wait_user(id, &allocation) && allocation.result.fault == WAIT_NO_FAULT &&
                !allocation.result.status;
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

static int test_process_capacity(void) {
    u64 ids[TASK_MAX_BACKGROUND];
    unsigned count = 0;
    u64 flags = irq_save();
    for (; count < TASK_MAX_BACKGROUND; count++) {
        ids[count] = task_create_user(USER_READ_PROBE, 0x10400);
        if (!ids[count])
            break;
    }
    u64 extra = task_create_user(USER_READ_PROBE, 0x10400);
    irq_restore(flags);
    int passed = count == TASK_MAX_BACKGROUND && !extra;
    struct user_process child;
    for (unsigned i = 0; i < count; i++) {
        if (!task_wait_user(ids[i], &child) || child.result.fault != 14 ||
            child.result.address != 0x10400 || child.result.error != 5)
            passed = 0;
    }
    if (extra)
        task_wait_user(extra, &child);
    return passed;
}

void process_selftest(void) {
    if (task_count() != 1) {
        print("Wait for background tasks to exit before proctest.\n");
        return;
    }
    u32 before = pmm_free_pages();
    struct user_process result;
    u64 id = task_create_user(USER_PROCESS_PROBE, 0);
    int wait = task_wait_user(id, &result) && result.result.fault == WAIT_NO_FAULT &&
               !result.result.status;
    id = task_create_user(USER_PROCESS_PROBE, 1);
    int orphan = task_wait_user(id, &result) && result.result.fault == WAIT_NO_FAULT &&
                 !result.result.status;
    /* Give the orphan a chance to run, even if its parent exited first. */
    task_sleep(2);
    orphan = orphan && task_count() == 1 && pmm_free_pages() == before;
    int capacity = test_process_capacity();
    int cleanup = task_count() == 1 && pmm_free_pages() == before;
    print(wait ? "Spawn, wait and pointer checks: PASS\n" : "Spawn, wait and pointer checks: FAIL\n");
    print(orphan ? "Orphan cleanup: PASS\n" : "Orphan cleanup: FAIL\n");
    print(capacity ? "Process capacity and fault status: PASS\n" : "Process capacity and fault status: FAIL\n");
    print(cleanup ? "Process resource reclamation: PASS\n" : "Process resource reclamation: FAIL\n");
    print(wait && orphan && capacity && cleanup ? "Process self-test passed.\n"
                                                : "Process self-test failed.\n");
}
