#include "userlib.h"

/* MinGW's freestanding driver may emit this constructor hook. */
void __main(void) {
}

long long syscall1(long long number, long long first) {
    long long result;
    __asm__ volatile ("int $0x81" : "=a"(result) : "a"(number), "D"(first)
                      : "rcx", "r11", "memory", "cc");
    return result;
}

long long syscall2(long long number, long long first, long long second) {
    long long result;
    __asm__ volatile ("int $0x81" : "=a"(result) : "a"(number), "D"(first), "S"(second)
                      : "rcx", "r11", "memory", "cc");
    return result;
}

long long syscall3(long long number, long long first, long long second, long long third) {
    long long result;
    __asm__ volatile ("int $0x81" : "=a"(result) : "a"(number), "D"(first),
                      "S"(second), "d"(third) : "rcx", "r11", "memory", "cc");
    return result;
}

void exit(int status) {
    syscall1(SYS_EXIT, status);
    for (;;)
        __asm__ volatile ("hlt");
}

void _exit(int status) {
    exit(status);
}

long long write(const char *text, usize length) {
    return syscall2(SYS_WRITE, (long long)(unsigned long long)text, (long long)length);
}

usize strlen(const char *text) {
    usize length = 0;
    while (text[length])
        length++;
    return length;
}

int puts(const char *text) {
    usize length = strlen(text);
    return write(text, length) == (long)length && write("\n", 1) == 1 ? 0 : -1;
}

int key(void) {
    usize value = 0;
    return read(0, &value, sizeof(value)) == (long long)sizeof(value) ? (int)value : 0;
}

int command(char *line) {
    return (int)syscall2(SYS_COMMAND, (long long)(unsigned long long)line, strlen(line));
}

long long spawn(const char *path) {
    return syscall2(SYS_SPAWN, (long long)(unsigned long long)path, strlen(path));
}

long long wait_process(long long pid, void *result) {
    return syscall2(SYS_WAIT, pid, (long long)(unsigned long long)result);
}

long long exec(const char *path) {
    return execve(path, 0, 0);
}

long long execve(const char *path, const char *const argv[], const char *const envp[]) {
    return syscall3(SYS_EXECVE, (long long)(unsigned long long)path,
                    (long long)(unsigned long long)argv,
                    (long long)(unsigned long long)envp);
}

long long waitpid(long long pid, void *result) {
    return wait_process(pid, result);
}

long long waitpid_poll(long long pid, void *result) {
    return syscall2(SYS_WAIT_POLL, pid, (long long)(unsigned long long)result);
}

long long fork(void) {
    return syscall1(SYS_FORK, 0);
}

int pipe(int descriptors[2]) {
    return (int)syscall1(SYS_PIPE, (long long)(unsigned long long)descriptors);
}

int dup2(int old_fd, int new_fd) {
    return (int)syscall2(SYS_DUP2, old_fd, new_fd);
}

int open(const char *path, int flags) {
    (void)flags;
    return (int)syscall2(SYS_OPEN, (long long)(unsigned long long)path,
                         (long long)strlen(path));
}

long long read(int fd, void *buffer, usize size) {
    return syscall3(SYS_READ, fd, (long long)(unsigned long long)buffer, size);
}

long long fd_write(int fd, const void *buffer, usize size) {
    return syscall3(SYS_FD_WRITE, fd, (long long)(unsigned long long)buffer, size);
}

int close(int fd) {
    return (int)syscall1(SYS_CLOSE, fd);
}

long long seek(int fd, usize offset) {
    return syscall2(SYS_SEEK, fd, offset);
}

void *memcpy(void *destination, const void *source, usize size) {
    unsigned char *out = destination;
    const unsigned char *in = source;
    for (usize i = 0; i < size; i++)
        out[i] = in[i];
    return destination;
}

void *memset(void *destination, int value, usize size) {
    unsigned char *out = destination;
    for (usize i = 0; i < size; i++)
        out[i] = (unsigned char)value;
    return destination;
}
