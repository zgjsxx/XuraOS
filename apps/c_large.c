#include "userlib.h"

static const volatile unsigned char padding[3600] = {[3599] = 7};

int main(void) {
    if (padding[3599] != 7)
        return 1;
    puts("Multi-page ELF PASS");
    return 0;
}
