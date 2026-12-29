#include "tasks.h"
#include "memory.h"
#include "console.h"
#include "fs.h"
#include "disk.h"
#include "shell.h"

#define TASK_COUNT (TASK_MAX_BACKGROUND + 2u)
#define STACK_PAGES 4u
#define STACK_SIZE (STACK_PAGES * PAGE_SIZE)
#define STACK_REGION 0x3000000000ull
#define STACK_STRIDE (STACK_SIZE + PAGE_SIZE)
#define IDLE_SLOT (TASK_COUNT - 1)
#define FILE_DESCRIPTOR_COUNT 8u
#define FILE_READ_CHUNK 256u
#define PIPE_COUNT 4u

enum descriptor_kind { DESCRIPTOR_FILE, DESCRIPTOR_INPUT, DESCRIPTOR_OUTPUT, DESCRIPTOR_PIPE_READ, DESCRIPTOR_PIPE_WRITE };
struct pipe_buffer { int used; unsigned read, write, count, readers, writers; u8 data[FILE_READ_CHUNK]; };

struct file_handle {
    int used;
    u64 offset;
    u16 file_id;
    u8 kind;
    u8 pipe_id;
};

enum task_state { UNUSED, READY, RUNNING, SLEEPING, BLOCKED, EXITED, ZOMBIE };

struct task {
    u64 id;
    const char *name;
    enum task_state state;
    struct interrupt_frame *frame;
    struct user_process process;
    u64 parent_id, waiting_for;
    void (*entry)(void *);
    void *argument;
    u64 wake;
    u64 ticks;
    u64 switches;
    unsigned slice;
    struct file_handle *files;
};

static struct task tasks[TASK_COUNT];
static u8 *idle_stack;
static unsigned current;
static u64 next_id = 2;
static u64 context_switches;
static int initialized;
static u8 descriptor_buffer[FILE_READ_CHUNK];
static char descriptor_path[64];
static struct pipe_buffer *pipes;
#define PIPE_WAIT_BASE 0x8000000000000000ull
static void reap_exited(void);
static u64 stack_base(unsigned slot);
static void release_stack(unsigned slot, unsigned pages);
static int allocate_stack(unsigned slot);
static void initialize_frame(struct task *task, u64 stack_top);

static void initialize_descriptors(struct task *task) {
    task->files = kmalloc(sizeof(struct file_handle) * FILE_DESCRIPTOR_COUNT);
    if (!task->files)
        return;
    for (unsigned i = 0; i < FILE_DESCRIPTOR_COUNT; i++)
        task->files[i] = (struct file_handle){0};
    task->files[0] = (struct file_handle){.used = 1, .kind = DESCRIPTOR_INPUT};
    task->files[1] = task->files[2] =
        (struct file_handle){.used = 1, .kind = DESCRIPTOR_OUTPUT};
}

static void pipe_wake(unsigned id) {
    for (unsigned slot = 1; slot < IDLE_SLOT; slot++)
        if (tasks[slot].state == BLOCKED && tasks[slot].waiting_for == PIPE_WAIT_BASE + id)
            tasks[slot].state = READY;
}

static void release_descriptor(struct file_handle *file) {
    if (!file->used)
        return;
    if (file->kind == DESCRIPTOR_PIPE_READ || file->kind == DESCRIPTOR_PIPE_WRITE) {
        struct pipe_buffer *pipe = &pipes[file->pipe_id];
        if (file->kind == DESCRIPTOR_PIPE_READ)
            pipe->readers--;
        else
            pipe->writers--;
        pipe_wake(file->pipe_id);
        if (!pipe->readers && !pipe->writers)
            pipe->used = 0;
    }
    *file = (struct file_handle){0};
}

static void release_task_descriptors(struct task *task) {
    if (!task->files)
        return;
    for (unsigned fd = 0; fd < FILE_DESCRIPTOR_COUNT; fd++)
        release_descriptor(&task->files[fd]);
}

static u64 fork_current(struct interrupt_frame *parent_frame) {
    u64 flags = irq_save();
    reap_exited();
    for (unsigned slot = 1; slot < IDLE_SLOT; slot++) {
        struct task *child = &tasks[slot];
        if (child->state != UNUSED)
            continue;
        if (!allocate_stack(slot))
            break;
        u64 root = user_space_clone(tasks[current].process.root);
        if (!root) {
            release_stack(slot, STACK_PAGES);
            break;
        }
        *child = (struct task){.id = next_id++, .name = "user-child", .state = READY,
                               .parent_id = tasks[current].id};
        child->process = tasks[current].process;
        child->process.root = root;
        child->files = kmalloc(sizeof(struct file_handle) * FILE_DESCRIPTOR_COUNT);
        if (!child->files) {
            user_space_destroy(root);
            release_stack(slot, STACK_PAGES);
            *child = (struct task){0};
            break;
        }
        for (unsigned fd = 0; fd < FILE_DESCRIPTOR_COUNT; fd++)
            child->files[fd] = tasks[current].files[fd];
        for (unsigned fd = 0; fd < FILE_DESCRIPTOR_COUNT; fd++) {
            if (child->files[fd].used && child->files[fd].kind == DESCRIPTOR_PIPE_READ)
                pipes[child->files[fd].pipe_id].readers++;
            if (child->files[fd].used && child->files[fd].kind == DESCRIPTOR_PIPE_WRITE)
                pipes[child->files[fd].pipe_id].writers++;
        }
        initialize_frame(child, stack_base(slot) + STACK_SIZE);
        *child->frame = *parent_frame;
        child->frame->rax = 0;
        u64 id = child->id;
        irq_restore(flags);
        return id;
    }
    irq_restore(flags);
    return (u64)-1;
}

static u64 stack_base(unsigned slot) {
    return STACK_REGION + slot * STACK_STRIDE + PAGE_SIZE;
}

static void release_stack(unsigned slot, unsigned pages) {
    for (unsigned page = 0; page < pages; page++) {
        u64 physical = vmm_unmap(stack_base(slot) + page * PAGE_SIZE);
        if (physical)
            pmm_free_page(physical);
    }
}

static int allocate_stack(unsigned slot) {
    for (unsigned page = 0; page < STACK_PAGES; page++) {
        u64 physical = pmm_alloc_page();
        if (!physical || !vmm_map(stack_base(slot) + page * PAGE_SIZE, physical)) {
            if (physical)
                pmm_free_page(physical);
            release_stack(slot, page);
            return 0;
        }
    }
    return 1;
}

static void task_start(void) {
    struct task *task = &tasks[current];
    task->entry(task->argument);
    task_exit();
}

static void idle(void *unused) {
    (void)unused;
    for (;;)
        __asm__ volatile ("sti; hlt" : : : "memory");
}

static void initialize_frame(struct task *task, u64 stack_top) {
    /* At a SysV function entry, RSP is 8 modulo 16. The synthetic return
       address is never used because task_start calls task_exit. */
    u64 rsp = stack_top - 8;
    *(u64 *)rsp = 0;
    struct interrupt_frame *frame = (struct interrupt_frame *)(rsp - sizeof(*frame));
    *frame = (struct interrupt_frame){0};
    frame->rip = (u64)task_start;
    frame->cs = 0x08;
    frame->rflags = 0x202;
    frame->rsp = rsp;
    frame->ss = 0x10;
    task->frame = frame;
}

void tasks_init(void) {
    u64 flags = irq_save();
    user_init();
    idle_stack = kmalloc(4096);
    if (!idle_stack) {
        irq_restore(flags);
        return;
    }
    tasks[0] = (struct task){.id = 1, .name = "shell", .state = RUNNING,
                            .switches = 1};
    tasks[IDLE_SLOT] = (struct task){.name = "idle", .state = READY, .entry = idle};
    initialize_frame(&tasks[IDLE_SLOT], (u64)idle_stack + 4096);
    initialized = 1;
    irq_restore(flags);
}

/* Called only with interrupts disabled, on a different stack from the
   exited task. A slot becomes reusable only after its mappings are gone. */
static void reap_exited(void) {
    for (unsigned slot = 1; slot < IDLE_SLOT; slot++) {
        struct task *task = &tasks[slot];
        if (slot != current && task->state == EXITED) {
            if (task->process.root) {
                user_space_destroy(task->process.root);
                task->process.root = 0;
            }
            release_stack(slot, STACK_PAGES);
            kfree(task->files);
            task->frame = 0;
            task->state = ZOMBIE;
        }
        if (task->state == ZOMBIE && !task->parent_id)
            *task = (struct task){0};
    }
}

static struct task *find_task(u64 id) {
    for (unsigned slot = 0; slot < IDLE_SLOT; slot++) {
        if (tasks[slot].state != UNUSED && tasks[slot].id == id)
            return &tasks[slot];
    }
    return 0;
}

static u64 create_task(const char *name, void (*entry)(void *), void *argument,
                       int user, u64 mode, u64 value) {
    u64 flags = irq_save();
    reap_exited();
    u64 id = 0;
    for (unsigned slot = 1; slot < IDLE_SLOT; slot++) {
        if (tasks[slot].state != UNUSED)
            continue;
        if (!allocate_stack(slot))
            break;
        struct task *task = &tasks[slot];
        *task = (struct task){.name = name, .entry = entry, .argument = argument};
        initialize_frame(task, stack_base(slot) + STACK_SIZE);
        if (user && !user_load(&task->process, task->frame, mode, value)) {
            release_stack(slot, STACK_PAGES);
            *task = (struct task){0};
            break;
        }
        if (user)
            task->parent_id = tasks[current].id;
        if (user) {
            initialize_descriptors(task);
            if (!task->files) {
                release_stack(slot, STACK_PAGES);
                *task = (struct task){0};
                break;
            }
        }
        task->id = id = next_id++;
        task->state = READY;
        break;
    }
    irq_restore(flags);
    return id;
}

u64 task_create(const char *name, void (*entry)(void *), void *argument) {
    if (!initialized || !name || !entry)
        return 0;
    return create_task(name, entry, argument, 0, 0, 0);
}

u64 task_create_user(u64 mode, u64 argument) {
    if (!initialized)
        return 0;
    return create_task("user", 0, 0, 1, mode, argument);
}

static struct interrupt_frame *schedule(struct interrupt_frame *frame) {
    struct task *previous = &tasks[current];
    previous->frame = frame;
    previous->slice = 0;
    if (previous->state == RUNNING)
        previous->state = READY;

    unsigned selected = IDLE_SLOT;
    for (unsigned step = 1; step <= TASK_COUNT; step++) {
        unsigned slot = (current + step) % TASK_COUNT;
        if (slot != IDLE_SLOT && tasks[slot].state == READY) {
            selected = slot;
            break;
        }
    }
    if (selected != current) {
        context_switches++;
        tasks[selected].switches++;
    }
    current = selected;
    tasks[current].state = RUNNING;
    u64 root = tasks[current].process.root;
    if (root)
        user_set_kernel_stack(stack_base(current) + STACK_SIZE);
    activate_address_space(root);
    return tasks[current].frame;
}

/* The task table is also the wait queue: a blocked parent records the
   exact child it needs. Interrupts stay disabled from lookup to suspension. */
int task_wait_user(u64 id, struct user_process *result) {
    u64 flags = irq_save();
    struct task *parent = &tasks[current];
    struct task *child = find_task(id);
    if (!child || child->parent_id != parent->id) {
        irq_restore(flags);
        return 0;
    }
    while (child->state != EXITED && child->state != ZOMBIE) {
        parent->waiting_for = id;
        parent->state = BLOCKED;
        task_yield();
        parent->waiting_for = 0;
    }
    reap_exited();
    *result = child->process;
    *child = (struct task){0};
    irq_restore(flags);
    return 1;
}

int task_wait_user_poll(u64 id, struct user_process *result) {
    u64 flags = irq_save();
    struct task *parent = &tasks[current];
    struct task *child = find_task(id);
    if (!child || child->parent_id != parent->id ||
        (child->state != EXITED && child->state != ZOMBIE)) {
        irq_restore(flags);
        return 0;
    }
    reap_exited();
    *result = child->process;
    *child = (struct task){0};
    irq_restore(flags);
    return 1;
}

static void finish_process(struct task *task) {
    release_task_descriptors(task);
    /* Orphans belong to the kernel. Their exit records need no waiter. */
    for (unsigned slot = 1; slot < IDLE_SLOT; slot++) {
        if (tasks[slot].parent_id == task->id)
            tasks[slot].parent_id = 0;
    }
    struct task *parent = find_task(task->parent_id);
    if (parent && parent->state == BLOCKED && parent->waiting_for == task->id)
        parent->state = READY;
    task->state = EXITED;
}

/* The terminal has one foreground job. Its owner synchronously reaps
   the direct children it registered before returning to the prompt. */
static u64 foreground_children[2];
static int foreground_active, foreground_pending, foreground_interrupted;

int task_console_interrupt(void) {
    if (!foreground_active)
        return 0;
    foreground_pending = 1;
    return 1;
}

static int wait_foreground(u64 first, u64 second) {
    struct task *left = find_task(first);
    struct task *right = second ? find_task(second) : 0;
    u64 owner = tasks[current].id;
    if (foreground_active || !left || left->parent_id != owner ||
        (second && (!right || right == left || right->parent_id != owner)))
        return -1;

    foreground_children[0] = first;
    foreground_children[1] = second;
    foreground_active = 1;
    int status = 0;
    for (unsigned i = 0; i < 2 && foreground_children[i]; i++) {
        struct user_process child;
        if (!task_wait_user(foreground_children[i], &child))
            status |= FOREGROUND_FAILED;
        else if (child.result.fault != WAIT_NO_FAULT)
            status |= FOREGROUND_FAULT;
        else if (child.result.status)
            status |= FOREGROUND_FAILED;
    }
    foreground_active = 0;
    foreground_pending = 0;
    if (foreground_interrupted) {
        foreground_interrupted = 0;
        return FOREGROUND_INTERRUPTED;
    }
    return status;
}

static void interrupt_foreground(void) {
    foreground_pending = 0;
    foreground_interrupted = 1;
    for (unsigned i = 0; i < 2; i++) {
        struct task *task = find_task(foreground_children[i]);
        if (!task || task->state == EXITED || task->state == ZOMBIE)
            continue;
        task->process.result.status = 130;
        finish_process(task);
    }
}

static void sleep_current(u64 ticks) {
    if (ticks > 0x7fffffffffffffffull)
        ticks = 0x7fffffffffffffffull;
    tasks[current].wake = interrupts_ticks() + ticks;
    tasks[current].state = SLEEPING;
}

static int copy_user_path(struct user_process *process, u64 address, u64 length,
                          char *path) {
    if (!length || length > SPAWN_PATH_MAX ||
        !user_copy_from(process->root, (u8 *)path, address, length))
        return 0;
    for (u64 i = 0; i < length; i++)
        if (!path[i])
            return 0;
    path[length] = 0;
    return 1;
}

static int copy_exec_vector(u64 root, u64 vector, char destination[][USER_EXEC_STRING_MAX],
                            unsigned *count) {
    *count = 0;
    if (!vector)
        return 1;
    for (;;) {
        if (*count >= USER_EXEC_VECTOR_MAX)
            return 0;
        u64 address;
        if (!user_copy_from(root, (u8 *)&address, vector + *count * sizeof(u64), sizeof(address)))
            return 0;
        if (!address)
            return 1;
        unsigned length = 0;
        while (length + 1 < USER_EXEC_STRING_MAX) {
            u8 value;
            if (!user_copy_from(root, &value, address + length, 1))
                return 0;
            destination[*count][length++] = (char)value;
            if (!value)
                break;
        }
        if (!length || destination[*count][length - 1])
            return 0;
        (*count)++;
    }
}

static int copy_user_cstring(u64 root, u64 address, char *destination, unsigned capacity) {
    if (!address || !capacity)
        return 0;
    for (unsigned i = 0; i + 1 < capacity; i++) {
        u8 value;
        if (!user_copy_from(root, &value, address + i, 1))
            return 0;
        destination[i] = (char)value;
        if (!value)
            return 1;
    }
    return 0;
}

static int open_file(struct task *task, struct user_process *process,
                     u64 address, u64 length) {
    if (length >= sizeof(descriptor_path) ||
        !copy_user_path(process, address, length, descriptor_path) ||
        !disk_try_lock())
        return -1;
    int file_id = fs_file_id(descriptor_path);
    disk_unlock();
    if (file_id <= 0)
        return -1;
    for (unsigned fd = 3; fd < FILE_DESCRIPTOR_COUNT; fd++) {
        if (!task->files[fd].used) {
            task->files[fd].used = 1;
            task->files[fd].offset = 0;
            task->files[fd].file_id = (u16)file_id;
            return (int)fd;
        }
    }
    return -1;
}

static int allocate_fd(struct task *task, enum descriptor_kind kind, unsigned pipe_id) {
    for (unsigned fd = 3; fd < FILE_DESCRIPTOR_COUNT; fd++) {
        if (!task->files[fd].used) {
            task->files[fd] = (struct file_handle){.used = 1, .kind = kind,
                                                   .pipe_id = (u8)pipe_id};
            return (int)fd;
        }
    }
    return -1;
}

static int create_pipe(struct task *task, struct user_process *process, u64 address) {
    if (!pipes) {
        pipes = kmalloc(sizeof(struct pipe_buffer) * PIPE_COUNT);
        if (!pipes)
            return -1;
        for (unsigned i = 0; i < PIPE_COUNT; i++)
            pipes[i].used = 0;
    }
    int read_fd = -1, write_fd = -1;
    for (unsigned i = 0; i < PIPE_COUNT; i++) {
        if (!pipes[i].used) {
            pipes[i] = (struct pipe_buffer){.used = 1, .readers = 1, .writers = 1};
            read_fd = allocate_fd(task, DESCRIPTOR_PIPE_READ, i);
            write_fd = allocate_fd(task, DESCRIPTOR_PIPE_WRITE, i);
            if (read_fd >= 0 && write_fd >= 0) {
                int descriptors[2] = {read_fd, write_fd};
                if (user_copy_to(process->root, address, (const u8 *)descriptors,
                                 sizeof(descriptors)))
                    return 0;
            }
            if (read_fd >= 0) task->files[read_fd].used = 0;
            if (write_fd >= 0) task->files[write_fd].used = 0;
            pipes[i] = (struct pipe_buffer){0};
            return -1;
        }
    }
    return -1;
}

/* Syscall handlers run with interrupts disabled. Keep the syscall's
   kernel stack across a context switch and recheck the condition on wake. */
static void pipe_sleep(struct task *task, unsigned id) {
    task->waiting_for = PIPE_WAIT_BASE + id;
    task->state = BLOCKED;
    task_yield();
    task->waiting_for = 0;
}

static u64 read_file(struct task *task, struct user_process *process,
                     u64 fd, u64 address, u64 size) {
    if (!task->files || fd >= FILE_DESCRIPTOR_COUNT || !task->files[fd].used ||
        !size || size > FILE_READ_CHUNK)
        return (u64)-1;
    if (task->files[fd].kind == DESCRIPTOR_INPUT) {
        if (size < sizeof(u64))
            return (u64)-1;
        int input = console_key();
        if (!input)
            return 0;
        u64 value = (u64)(unsigned)input;
        return user_copy_to(process->root, address, (const u8 *)&value, sizeof(value))
                   ? sizeof(value) : (u64)-1;
    }
    if (task->files[fd].kind == DESCRIPTOR_PIPE_READ) {
        struct pipe_buffer *pipe = &pipes[task->files[fd].pipe_id];
        if (!user_writable(process->root, address, size))
            return (u64)-1;
        while (!pipe->count && pipe->writers)
            pipe_sleep(task, task->files[fd].pipe_id);
        if (!pipe->count)
            return 0;
        unsigned count = pipe->count < size ? pipe->count : (unsigned)size;
        for (unsigned i = 0; i < count; i++) {
            descriptor_buffer[i] = pipe->data[pipe->read];
            pipe->read = (pipe->read + 1) % FILE_READ_CHUNK;
        }
        pipe->count -= count;
        pipe_wake(task->files[fd].pipe_id);
        if (!user_copy_to(process->root, address, descriptor_buffer, count))
            return (u64)-1;
        return count;
    }
    if (task->files[fd].kind != DESCRIPTOR_FILE)
        return (u64)-1;
    if (!disk_try_lock())
        return (u64)-1;
    int count = fs_read_id_at(task->files[fd].file_id, descriptor_buffer,
                              (unsigned)task->files[fd].offset, (unsigned)size);
    disk_unlock();
    if (count < 0 || !user_copy_to(process->root, address, descriptor_buffer, (u64)count))
        return (u64)-1;
    task->files[fd].offset += (u64)count;
    return (u64)count;
}

static u64 write_file(struct task *task, struct user_process *process,
                      u64 fd, u64 address, u64 size) {
    if (fd >= FILE_DESCRIPTOR_COUNT || !task->files[fd].used || size > FILE_READ_CHUNK)
        return (u64)-1;
    struct file_handle *file = &task->files[fd];
    if (file->kind == DESCRIPTOR_OUTPUT)
        return user_write(process->root, address, size);
    if (file->kind != DESCRIPTOR_FILE && file->kind != DESCRIPTOR_PIPE_WRITE)
        return (u64)-1;
    if (!size)
        return 0;
    if (file->kind == DESCRIPTOR_PIPE_WRITE) {
        if (!user_copy_from(process->root, descriptor_buffer, address, size))
            return (u64)-1;
        struct pipe_buffer *pipe = &pipes[file->pipe_id];
        while (pipe->readers && pipe->count == FILE_READ_CHUNK)
            pipe_sleep(task, file->pipe_id);
        if (!pipe->readers ||
            !user_copy_from(process->root, descriptor_buffer, address, size))
            return (u64)-1;
        unsigned count = FILE_READ_CHUNK - pipe->count;
        if (count > size)
            count = (unsigned)size;
        for (unsigned i = 0; i < count; i++) {
            pipe->data[pipe->write] = descriptor_buffer[i];
            pipe->write = (pipe->write + 1) % FILE_READ_CHUNK;
        }
        pipe->count += count;
        pipe_wake(file->pipe_id);
        return count;
    }
    if (!user_copy_from(process->root, descriptor_buffer, address, size) || !disk_try_lock())
        return (u64)-1;
    int count = fs_write_id_at(file->file_id, descriptor_buffer, (unsigned)file->offset,
                               (unsigned)size);
    disk_unlock();
    if (count >= 0)
        file->offset += (u64)count;
    return (u64)count;
}

struct interrupt_frame *task_user_interrupt(struct interrupt_frame *frame) {
    struct task *task = &tasks[current];
    struct user_process *process = &task->process;
    if (frame->vector != USER_CALL_VECTOR) {
        process->result.fault = frame->vector;
        process->result.error = frame->error;
        process->result.address = frame->rip;
        if (frame->vector == 14)
            __asm__ volatile ("mov %%cr2, %0" : "=r"(process->result.address));
        finish_process(task);
        return schedule(frame);
    }
    switch (frame->rax) {
    case SYS_GETPID:
        frame->rax = task->id;
        return frame;
    case SYS_WRITE:
        frame->rax = write_file(task, process, 1, frame->rdi, frame->rsi);
        return frame;
    case SYS_OPEN:
        frame->rax = (u64)open_file(task, process, frame->rdi, frame->rsi);
        return frame;
    case SYS_READ:
        frame->rax = read_file(task, process, frame->rdi, frame->rsi, frame->rdx);
        return frame;
    case SYS_FD_WRITE:
        frame->rax = write_file(task, process, frame->rdi, frame->rsi, frame->rdx);
        return frame;
    case SYS_CLOSE:
        if (frame->rdi < FILE_DESCRIPTOR_COUNT &&
            task->files[frame->rdi].used) {
            release_descriptor(&task->files[frame->rdi]);
            frame->rax = 0;
        } else {
            frame->rax = (u64)-1;
        }
        return frame;
    case SYS_SEEK:
        if (frame->rdi < FILE_DESCRIPTOR_COUNT &&
            task->files[frame->rdi].used &&
            task->files[frame->rdi].kind == DESCRIPTOR_FILE && frame->rsi <= FS_FILE_SIZE) {
            task->files[frame->rdi].offset = frame->rsi;
            frame->rax = frame->rsi;
        } else {
            frame->rax = (u64)-1;
        }
        return frame;
    case SYS_PIPE:
        frame->rax = create_pipe(task, process, frame->rdi);
        return frame;
    case SYS_DUP2:
        if (task->files && frame->rdi < FILE_DESCRIPTOR_COUNT &&
            task->files[frame->rdi].used &&
            frame->rsi < FILE_DESCRIPTOR_COUNT) {
            if (frame->rdi == frame->rsi) {
                frame->rax = frame->rsi;
                return frame;
            }
            release_descriptor(&task->files[frame->rsi]);
            task->files[frame->rsi] = task->files[frame->rdi];
            task->files[frame->rsi].used = 1;
            if (task->files[frame->rsi].kind == DESCRIPTOR_PIPE_READ)
                pipes[task->files[frame->rsi].pipe_id].readers++;
            if (task->files[frame->rsi].kind == DESCRIPTOR_PIPE_WRITE)
                pipes[task->files[frame->rsi].pipe_id].writers++;
            frame->rax = frame->rsi;
        } else {
            frame->rax = (u64)-1;
        }
        return frame;
    case SYS_KEY:
        frame->rax = (u64)console_key();
        return frame;
    case SYS_COMMAND: {
        char line[SHELL_LINE_SIZE];
        frame->rax = (u64)-1;
        if (frame->rsi < SHELL_LINE_SIZE &&
            user_copy_from(process->root, (u8 *)line, frame->rdi, frame->rsi)) {
            line[frame->rsi] = 0;
            if (disk_try_lock()) {
                frame->rax = kernel_storage_command(line) || fs_command(line);
                disk_unlock();
            }
        }
        return frame;
    }
    case SYS_SPAWN:
        frame->rax = user_spawn(process->root, frame->rdi, frame->rsi);
        return frame;
    case SYS_EXEC:
    {
        char path[SPAWN_PATH_MAX + 1];
        struct user_exec_info info = {0};
        frame->rax = (u64)-1;
        if (frame->rsi && frame->rsi <= SPAWN_PATH_MAX &&
            user_copy_from(process->root, (u8 *)path, frame->rdi, frame->rsi)) {
            int valid = 1;
            for (u64 i = 0; i < frame->rsi; i++)
                if (!path[i])
                    valid = 0;
            path[frame->rsi] = 0;
            if (valid && user_exec(process, frame, path, &info)) {
                activate_address_space(process->root);
                frame->rax = 0;
            }
        }
        return frame;
    }
    case SYS_EXECVE: {
        char path[SPAWN_PATH_MAX + 1];
        struct user_exec_info info = {0};
        frame->rax = (u64)-1;
        if (copy_user_cstring(process->root, frame->rdi, path, sizeof(path)) &&
            copy_exec_vector(process->root, frame->rsi, info.args, &info.argc) &&
            copy_exec_vector(process->root, frame->rdx, info.env, &info.envc) &&
            user_exec(process, frame, path, &info)) {
            activate_address_space(process->root);
            frame->rax = 0;
        }
        return frame;
    }
    case SYS_FORK:
        frame->rax = fork_current(frame);
        return frame;
    case SYS_WAIT: {
        struct user_process child;
        frame->rax = (u64)-1;
        if (user_writable(process->root, frame->rsi, sizeof(child.result)) &&
            task_wait_user(frame->rdi, &child) &&
            user_copy_to(process->root, frame->rsi, (const u8 *)&child.result, sizeof(child.result)))
            frame->rax = frame->rdi;
        return frame;
    }
    case SYS_WAIT_FOREGROUND:
        frame->rax = (u64)wait_foreground(frame->rdi, frame->rsi);
        return frame;
    case SYS_WAIT_POLL: {
        struct user_process child;
        frame->rax = (u64)-1;
        if (user_writable(process->root, frame->rsi, sizeof(child.result)) &&
            task_wait_user_poll(frame->rdi, &child) &&
            user_copy_to(process->root, frame->rsi, (const u8 *)&child.result, sizeof(child.result)))
            frame->rax = frame->rdi;
        return frame;
    }
    case SYS_ALLOC_PAGE:
        frame->rax = user_alloc_page(process->root);
        return frame;
    case SYS_FREE_PAGE:
        frame->rax = user_free_page(process->root, frame->rdi) ? 0 : (u64)-1;
        return frame;
    case SYS_TICKS:
        frame->rax = interrupts_ticks();
        return frame;
    case SYS_SLEEP:
        if (frame->rdi)
            sleep_current(frame->rdi);
        break;
    case SYS_YIELD:
        break;
    case SYS_EXIT:
        process->result.status = frame->rdi;
        finish_process(task);
        break;
    default:
        frame->rax = (u64)-1;
        return frame;
    }
    frame->rax = 0;
    return schedule(frame);
}

struct interrupt_frame *task_on_tick(struct interrupt_frame *frame, u64 now) {
    if (!initialized)
        return frame;
    reap_exited();
    if (foreground_active && foreground_pending) {
        interrupt_foreground();
        return schedule(frame);
    }
    int woke = 0;
    for (unsigned slot = 0; slot < IDLE_SLOT; slot++) {
        if (tasks[slot].state == SLEEPING && (long long)(now - tasks[slot].wake) >= 0) {
            tasks[slot].state = READY;
            woke = 1;
        }
    }
    struct task *task = &tasks[current];
    task->ticks++;
    if (++task->slice >= TASK_QUANTUM || (current == IDLE_SLOT && woke)) {
        if (task->process.root && (frame->cs & 3) == 3)
            task->process.preemptions++;
        return schedule(frame);
    }
    return frame;
}

struct interrupt_frame *task_on_yield(struct interrupt_frame *frame) {
    if (!initialized)
        return frame;
    reap_exited();
    return schedule(frame);
}

void task_yield(void) {
    __asm__ volatile ("int $0x80" : : : "memory");
}

void task_sleep(u64 ticks) {
    if (!ticks) {
        task_yield();
        return;
    }
    u64 flags = irq_save();
    sleep_current(ticks);
    task_yield();
    irq_restore(flags);
}

void task_exit(void) {
    irq_save();
    finish_process(&tasks[current]);
    task_yield();
    for (;;)
        __asm__ volatile ("cli; hlt");
}

int task_alive(u64 id) {
    u64 flags = irq_save();
    reap_exited();
    struct task *task = find_task(id);
    int alive = task && task->state != EXITED && task->state != ZOMBIE;
    irq_restore(flags);
    return alive;
}

unsigned task_count(void) {
    u64 flags = irq_save();
    reap_exited();
    unsigned count = 0;
    for (unsigned slot = 0; slot < IDLE_SLOT; slot++) {
        if (tasks[slot].state != UNUSED)
            count++;
    }
    irq_restore(flags);
    return count;
}

void task_list(void) {
    static const char *const state_names[] = {
        "unused", "ready", "running", "sleeping", "blocked", "exited", "zombie"
    };
    struct task_view { u64 id, ticks, switches; enum task_state state; const char *name; };
    struct task_view snapshot[TASK_COUNT];
    u64 flags = irq_save();
    reap_exited();
    for (unsigned slot = 0; slot < TASK_COUNT; slot++)
        snapshot[slot] = (struct task_view){tasks[slot].id, tasks[slot].ticks,
                                           tasks[slot].switches, tasks[slot].state,
                                           tasks[slot].name};
    u64 switches = context_switches;
    irq_restore(flags);
    print("ID  State  CPU ticks  Switch-ins  Name\n");
    for (unsigned slot = 0; slot < TASK_COUNT; slot++) {
        const struct task_view *task = &snapshot[slot];
        if (task->state == UNUSED)
            continue;
        print_number(task->id);
        print("  ");
        print(state_names[task->state]);
        print("  ");
        print_number(task->ticks);
        print("  ");
        print_number(task->switches);
        print("  ");
        print(task->name);
        print("\n");
    }
    print("Context switches: ");
    print_number(switches);
    print("\n");
}

static void demo_worker(void *unused) {
    (void)unused;
    for (unsigned round = 0; round < 5; round++) {
        u64 start = interrupts_ticks();
        while (interrupts_ticks() - start < 20)
            __asm__ volatile ("pause");
        task_sleep(40);
    }
}

void task_spawn_demo(void) {
    u64 id = task_create("demo", demo_worker, 0);
    if (!id) {
        print("Unable to create task.\n");
        return;
    }
    print("Started demo task ");
    print_number(id);
    print(".\n");
}
