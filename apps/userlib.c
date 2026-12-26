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

void exit(int status) {
    syscall1(SYS_EXIT, status);
    for (;;)
        __asm__ volatile ("hlt");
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
