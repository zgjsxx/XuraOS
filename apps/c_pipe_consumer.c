#include "userlib.h"
int main(void) {
    char buffer[64]; long long count = 0;
    while (!count) { count = read(0, buffer, sizeof(buffer)); if (!count) syscall1(SYS_YIELD, 0); }
    fd_write(1, buffer, (usize)count); return 0;
}
