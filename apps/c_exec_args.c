#include "userlib.h"
int main(void) {
    char *args[] = {"c_args.elf", "alpha", "beta", 0};
    char *env[] = {"MODE=test", 0};
    long long child = fork();
    if (child < 0) return 1;
    if (child == 0) { if (execve("/c_args.elf", (const char *const *)args, (const char *const *)env) < 0) _exit(127); _exit(127); }
    struct user_wait_result result;
    if (waitpid(child, &result) < 0 || result.status != 0) return 1;
    puts("parent observed execve"); return 0;
}
