#include "userlib.h"

int main(void) {
    char block[128];
    memset(block, 'X', sizeof(block));
    syscall1(SYS_SLEEP, 2);
    unsigned total = 0;
    while (total < 640) {
        unsigned remaining = 640 - total;
        unsigned size = remaining < sizeof(block) ? remaining : sizeof(block);
        long long count = write(block, size);
        if (count <= 0)
            return 1;
        total += (unsigned)count;
    }
    return 0;
}
