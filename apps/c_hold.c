#include "userlib.h"

int main(void) {
    static const char message[] = "Foreground program running.\n";
    fd_write(2, message, sizeof(message) - 1);
    for (;;)
        __asm__ volatile ("pause");
}
