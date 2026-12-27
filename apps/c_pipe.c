#include "userlib.h"
int main(void) {
    int descriptors[2];
    if (pipe(descriptors) < 0) return 1;
    long long child = fork();
    if (child < 0) return 1;
    if (child == 0) { close(descriptors[0]); fd_write(descriptors[1], "pipe message", 12); _exit(0); }
    close(descriptors[1]);
    char buffer[32];
    long long count = 0;
    while (!count) {
        count = read(descriptors[0], buffer, sizeof(buffer));
        if (!count)
            syscall1(SYS_YIELD, 0);
    }
    close(descriptors[0]);
    struct user_wait_result result;
    if (waitpid(child, &result) < 0 || count != 12 || result.status != 0) return 1;
    fd_write(1, buffer, (usize)count); return 0;
}
