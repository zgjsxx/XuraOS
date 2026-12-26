#ifndef XURA_USERLIB_H
#define XURA_USERLIB_H

#include "../kernel/user_abi.h"

typedef unsigned long long usize;

long long syscall1(long long number, long long first);
long long syscall2(long long number, long long first, long long second);
void exit(int status) __attribute__((noreturn));
long long write(const char *text, usize length);
usize strlen(const char *text);
int puts(const char *text);
void *memcpy(void *destination, const void *source, usize size);
void *memset(void *destination, int value, usize size);

#endif
