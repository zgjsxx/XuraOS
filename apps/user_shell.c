#include "userlib.h"

static void prompt(void) {
    write("xura> ", 6);
}

static void help(void) {
    puts("help  ls  cat  cd  pwd  mkdir  write  rm  echo");
    puts("run <program>  exit");
    puts("disk  install  note [text]");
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

#define KEY_UP 256
#define KEY_DOWN 257
#define KEY_LEFT 258
#define KEY_RIGHT 259
#define KEY_HOME 260
#define KEY_END 261
#define KEY_DELETE 262
#define HISTORY_SIZE 8

static char history[HISTORY_SIZE][256];
static usize history_count, history_next;

static void copy_line(char *destination, const char *source) {
    usize i = 0;
    while (source[i]) {
        destination[i] = source[i];
        i++;
    }
    destination[i] = 0;
}

static const char *history_at(usize distance) {
    return history[(history_next + HISTORY_SIZE - distance) % HISTORY_SIZE];
}

static void remember(const char *line) {
    if (!line[0])
        return;
    if (history_count && equal(line, history_at(1)))
        return;
    copy_line(history[history_next], line);
    history_next = (history_next + 1) % HISTORY_SIZE;
    if (history_count < HISTORY_SIZE)
        history_count++;
}

static void redraw(char *line, usize old_length, usize *cursor, usize length) {
    while (*cursor) {
        write("\b", 1);
        (*cursor)--;
    }
    write(line, length);
    for (usize i = length; i < old_length; i++)
        write(" ", 1);
    for (usize i = length; i < old_length; i++)
        write("\b", 1);
    *cursor = length;
}

static int read_line(char *line) {
    char draft[256];
    usize length = 0, cursor = 0, distance = 0;
    line[0] = 0;
    for (;;) {
        int input = key();
        if (!input) {
            syscall1(SYS_SLEEP, 1);
            continue;
        }
        if (input == '\n') {
            write("\n", 1);
            remember(line);
            return 1;
        }
        if (input == 3) {
            write("^C\n", 3);
            line[0] = 0;
            return 0;
        }
        if (input == KEY_LEFT || input == KEY_HOME) {
            while (cursor) {
                write("\b", 1);
                cursor--;
            }
        } else if (input == KEY_RIGHT || input == KEY_END) {
            while (cursor < length) {
                write(&line[cursor], 1);
                cursor++;
            }
        } else if (input == KEY_UP || input == KEY_DOWN) {
            if ((input == KEY_UP && distance == history_count) ||
                (input == KEY_DOWN && !distance))
                continue;
            if (!distance)
                copy_line(draft, line);
            distance = input == KEY_UP ? distance + 1 : distance - 1;
            usize old_length = length;
            length = 0;
            if (distance)
                copy_line(line, history_at(distance));
            else
                copy_line(line, draft);
            while (line[length])
                length++;
            redraw(line, old_length, &cursor, length);
        } else if (input == '\b' || input == KEY_DELETE) {
            if (input == '\b' && cursor) {
                cursor--;
                for (usize i = cursor; i < length; i++)
                    line[i] = line[i + 1];
                length--;
                redraw(line, length + 1, &cursor, length);
            } else if (input == KEY_DELETE && cursor < length) {
                for (usize i = cursor; i < length; i++)
                    line[i] = line[i + 1];
                length--;
                redraw(line, length + 1, &cursor, length);
            }
        } else if (input >= 32 && input <= 126 && length + 1 < 256) {
            for (usize i = length + 1; i > cursor; i--)
                line[i] = line[i - 1];
            line[cursor++] = (char)input;
            length++;
            write(line + cursor - 1, 1);
            if (cursor < length) {
                for (usize i = cursor; i < length; i++)
                    write(&line[i], 1);
                for (usize i = cursor; i < length; i++)
                    write("\b", 1);
            }
            distance = 0;
        }
    }
}

static void wait_job(long long first, long long second, int pipeline) {
    long long status = syscall2(SYS_WAIT_FOREGROUND, first, second);
    if (status < 0)
        puts("Unable to wait for program.");
    else if (status == FOREGROUND_INTERRUPTED)
        puts("^C");
    else if (status && pipeline)
        puts("Pipeline stage failed.");
    else if (status & FOREGROUND_FAULT)
        puts("Program terminated by exception.");
    else if (status)
        puts("Program exited with failure.");
}

static void run_program(const char *path) {
    long long pid = fork();
    if (pid < 0) {
        puts("Unable to start program.");
        return;
    }
    if (pid == 0) {
        if (exec(path) < 0)
            _exit(127);
        for (;;)
            syscall1(SYS_SLEEP, 1000000);
    }
    wait_job(pid, 0, 0);
}

static void run_redirected(char *command) {
    char *separator = command;
    while (*separator && *separator != '>')
        separator++;
    if (!*separator) {
        run_program(command);
        return;
    }
    *separator++ = 0;
    while (*separator == ' ')
        separator++;
    char *end = separator;
    while (*end && *end != ' ')
        end++;
    *end = 0;
    long long child = fork();
    if (child < 0) {
        puts("Unable to start program.");
        return;
    }
    if (child == 0) {
        int fd = open(separator, 1);
        if (fd < 0 || dup2(fd, 1) < 0)
            _exit(127);
        close(fd);
        if (exec(command) < 0)
            _exit(127);
        _exit(127);
    }
    wait_job(child, 0, 0);
}

static long long start_pipeline_stage(const char *path, const int descriptors[2], int target) {
    long long child = fork();
    if (!child) {
        if (dup2(descriptors[target], target) < 0)
            _exit(127);
        close(descriptors[0]);
        close(descriptors[1]);
        exec(path);
        _exit(127);
    }
    return child;
}

static void run_pipeline(char *command) {
    char *separator = command;
    while (*separator && !(separator[0] == ' ' && separator[1] == '|' && separator[2] == ' '))
        separator++;
    if (!*separator || !starts(separator + 3, "run ")) { puts("Invalid pipeline."); return; }
    *separator = 0;
    char *right = separator + 7;
    int descriptors[2];
    if (pipe(descriptors) < 0) { puts("Unable to create pipe."); return; }
    long long first = start_pipeline_stage(command, descriptors, 1);
    long long second = first < 0 ? -1 : start_pipeline_stage(right, descriptors, 0);
    close(descriptors[0]);
    close(descriptors[1]);
    if (first < 0 || second < 0)
        puts("Unable to start pipeline.");
    if (first > 0)
        wait_job(first, second > 0 ? second : 0, 1);
}

int main(void) {
    char line[256];
    for (;;) {
        prompt();
        if (!read_line(line) || !line[0])
            continue;
        if (equal(line, "help")) {
            help();
        } else if (equal(line, "version")) {
            puts("XuraOS 0.12.0 (x86-64 long mode)");
        } else if (starts(line, "echo ")) {
            puts(line + 5);
        } else if (equal(line, "exit")) {
            return 0;
        } else if (starts(line, "run ")) {
            char *pipeline = line + 4;
            if (pipeline[0] && pipeline[0] != ' ' && pipeline[0] != '\t') {
                char *mark = pipeline;
                while (*mark && *mark != '|') mark++;
                if (*mark) run_pipeline(pipeline); else run_redirected(pipeline);
            } else run_program(pipeline);
        } else if (!command(line)) {
            puts("Unknown command. Type 'help'.");
        }
    }
}
