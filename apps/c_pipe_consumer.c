#include "userlib.h"

int main(void) {
    char buffer[64];
    unsigned total = 0;
    for (;;) {
        long long count = read(0, buffer, sizeof(buffer));
        if (count < 0)
            return 1;
        if (!count)
            break;
        for (long long i = 0; i < count; i++)
            if (buffer[i] != 'X')
                return 1;
        if (!total)
            syscall1(SYS_SLEEP, 5);
        total += (unsigned)count;
    }
    if (total != 640)
        return 1;
    return puts("pipeline PASS") != 0;
}
