#ifndef XURA_USERLIB_H
#define XURA_USERLIB_H

#include "../kernel/user_abi.h"

typedef unsigned long long usize;

long long syscall1(long long number, long long first);
long long syscall2(long long number, long long first, long long second);
long long syscall3(long long number, long long first, long long second, long long third);
void exit(int status) __attribute__((noreturn));
long long write(const char *text, usize length);
usize strlen(const char *text);
int puts(const char *text);
int open(const char *path, int flags);
long long read(int fd, void *buffer, usize size);
long long fd_write(int fd, const void *buffer, usize size);
int close(int fd);
long long seek(int fd, usize offset);
void *memcpy(void *destination, const void *source, usize size);
void *memset(void *destination, int value, usize size);

#endif
