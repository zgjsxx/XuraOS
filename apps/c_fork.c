#include "userlib.h"

int main(void) {
    long long child = fork();
    if (child < 0) {
        puts("fork failed");
        return 1;
    }
    if (child == 0) {
        puts("fork child");
        _exit(0);
    }
    struct user_wait_result result;
    if (waitpid(child, &result) < 0 || result.status != 0) {
        puts("waitpid failed");
        return 1;
    }
    puts("fork parent");
    return 0;
}
