#ifndef XURA_USERLIB_H
#define XURA_USERLIB_H

#include "../kernel/user_abi.h"

typedef unsigned long long usize;
struct user_wait_result { usize status, fault, error, address; };

long long syscall1(long long number, long long first);
long long syscall2(long long number, long long first, long long second);
long long syscall3(long long number, long long first, long long second, long long third);
void exit(int status) __attribute__((noreturn));
void _exit(int status) __attribute__((noreturn));
long long write(const char *text, usize length);
usize strlen(const char *text);
int puts(const char *text);
int key(void);
int command(char *line);
long long spawn(const char *path);
long long wait_process(long long pid, void *result);
long long exec(const char *path);
long long execve(const char *path, const char *const argv[], const char *const envp[]);
long long waitpid(long long pid, void *result);
long long waitpid_poll(long long pid, void *result);
long long fork(void);
int pipe(int descriptors[2]);
int dup2(int old_fd, int new_fd);
int open(const char *path, int flags);
long long read(int fd, void *buffer, usize size);
long long fd_write(int fd, const void *buffer, usize size);
int close(int fd);
long long seek(int fd, usize offset);
void *memcpy(void *destination, const void *source, usize size);
void *memset(void *destination, int value, usize size);

#endif
