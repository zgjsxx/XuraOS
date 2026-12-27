#include "userlib.h"
static int same(const char *a, const char *b) { usize i = 0; while (a[i] && a[i] == b[i]) i++; return a[i] == 0 && b[i] == 0; }
int main(int argc, char **argv, char **envp) {
    if (argc != 3 || !same(argv[1], "alpha") || !same(argv[2], "beta") || !envp || !same(envp[0], "MODE=test")) { puts("execve arguments failed"); return 1; }
    puts("execve arguments PASS"); return 0;
}
