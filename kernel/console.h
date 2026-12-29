#ifndef XURA_CONSOLE_H
#define XURA_CONSOLE_H

#include "types.h"

void print(const char *text);
void print_number(u64 number);
void print_hex(u64 number);
void console_poll_input(void);
void console_putc(char c);
void console_left(void);
int console_key(void);
int console_decode_scancode(u8 code);

enum key_code {
    KEY_UP = 256, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_DELETE
};

#endif
