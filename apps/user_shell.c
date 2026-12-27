#include "userlib.h"

static void prompt(void) {
    puts("xura> ");
}

static void help(void) {
    puts("help  ls  cat  cd  pwd  mkdir  write  rm  echo");
    puts("run <program>  exit");
}

static int equal(const char *a, const char *b) {
    usize i = 0;
    while (a[i] && a[i] == b[i])
        i++;
    return a[i] == 0 && b[i] == 0;
}

static int starts(const char *line, const char *prefix) {
    usize i = 0;
    while (prefix[i] && line[i] == prefix[i])
        i++;
    return prefix[i] == 0;
}

static void run_program(const char *path) {
    long long pid = spawn(path);
    if (pid < 0) {
        puts("Unable to start program.");
        return;
    }
    struct user_wait_result result;
    if (wait_process(pid, &result) < 0) {
        puts("Unable to wait for program.");
        return;
    }
    if (result.fault != WAIT_NO_FAULT)
        puts("Program terminated by exception.");
}

int main(void) {
    char line[256];
    for (;;) {
        prompt();
        usize length = 0;
        line[0] = 0;
        for (;;) {
            int input = key();
            if (!input) {
                syscall1(SYS_SLEEP, 1);
                continue;
            }
            if (input == '\n') {
                write("\n", 1);
                break;
            }
            if (input == 3) {
                puts("^C");
                length = 0;
                line[0] = 0;
                break;
            }
            if (input == '\b' && length) {
                length--;
                line[length] = 0;
                write("\b \b", 3);
            } else if (input >= 32 && input <= 126 && length + 1 < sizeof(line)) {
                line[length++] = (char)input;
                line[length] = 0;
                write((const char *)&line[length - 1], 1);
            }
        }
        if (!line[0])
            continue;
        if (equal(line, "help")) {
            help();
        } else if (equal(line, "exit")) {
            return 0;
        } else if (starts(line, "run ")) {
            run_program(line + 4);
        } else if (!command(line)) {
            puts("Unknown command. Type 'help'.");
        }
    }
}
