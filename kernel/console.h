#ifndef XURA_CONSOLE_H
#define XURA_CONSOLE_H

#include "types.h"

void print(const char *text);
void print_number(u64 number);
void print_hex(u64 number);
void console_poll_input(void);

#endif
