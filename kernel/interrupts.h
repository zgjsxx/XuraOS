#ifndef XURA_INTERRUPTS_H
#define XURA_INTERRUPTS_H

#include "types.h"

#define TIMER_HZ 100u

void interrupts_init(void);
u64 interrupts_ticks(void);
u64 interrupts_keyboard_count(void);
int interrupts_keyboard_active(void);
int interrupts_keyboard_read(void);

#endif
