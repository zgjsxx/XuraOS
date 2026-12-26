#include "shell.h"
#include "console.h"
#include "tasks.h"

#define HISTORY_SIZE 8
static char history[HISTORY_SIZE][SHELL_LINE_SIZE];
static unsigned count, next;

static unsigned copy_line(char *dest, const char *source) {
    unsigned length = 0;
    while (source[length]) {
        dest[length] = source[length];
        length++;
    }
    dest[length] = 0;
    return length;
}

static const char *previous(unsigned distance) {
    return history[(next + HISTORY_SIZE - distance) % HISTORY_SIZE];
}

static void remember(const char *line) {
    if (!*line)
        return;
    if (count) {
        const char *last = previous(1);
        unsigned i = 0;
        while (line[i] && line[i] == last[i])
            i++;
        if (line[i] == last[i])
            return;
    }
    copy_line(history[next], line);
    next = (next + 1) % HISTORY_SIZE;
    if (count < HISTORY_SIZE)
        count++;
}

void shell_history(void) {
    for (unsigned i = count; i; i--) {
        print_number(count - i + 1);
        print("  ");
        print(previous(i));
        print("\n");
    }
}

/* Repaint only the changed suffix. Erase any leftover characters and
   return the cursor to the insertion position on both VGA and serial. */
static void redraw(const char *line, unsigned from, unsigned old_length,
                  unsigned length, unsigned cursor) {
    for (unsigned i = from; i < length; i++)
        console_putc(line[i]);
    for (unsigned i = length; i < old_length; i++)
        console_putc(' ');
    unsigned end = length > old_length ? length : old_length;
    while (end-- > cursor)
        console_left();
}

void shell_read(char *line) {
    char draft[SHELL_LINE_SIZE];
    unsigned length = 0, cursor = 0, distance = 0;
    line[0] = 0;
    for (;;) {
        int key = console_key();
        if (!key) {
            task_sleep(1);
            continue;
        }
        if (key == '\n' || key == 3) {
            if (key == 3) {
                print("^C");
                line[0] = 0;
            }
            console_putc('\n');
            remember(line);
            return;
        }
        if (key == KEY_LEFT || key == KEY_HOME) {
            unsigned target = key == KEY_HOME || !cursor ? 0 : cursor - 1;
            while (cursor > target) {
                console_left();
                cursor--;
            }
            continue;
        }
        if (key == KEY_RIGHT || key == KEY_END) {
            unsigned target = key == KEY_END || cursor == length ? length : cursor + 1;
            while (cursor < target)
                console_putc(line[cursor++]);
            continue;
        }
        unsigned old_length = length;
        if (key == KEY_UP || key == KEY_DOWN || key == 21) {
            if ((key == KEY_UP && distance == count) || (key == KEY_DOWN && !distance))
                continue;
            while (cursor) {
                console_left();
                cursor--;
            }
            if (key == 21) {
                distance = length = 0;
                line[0] = 0;
            } else {
                if (!distance)
                    copy_line(draft, line);
                distance = key == KEY_UP ? distance + 1 : distance - 1;
                length = copy_line(line, distance ? previous(distance) : draft);
            }
            redraw(line, 0, old_length, length, length);
            cursor = length;
        } else if ((key == '\b' && cursor) || (key == KEY_DELETE && cursor < length)) {
            if (key == '\b') {
                cursor--;
                if (cursor == length - 1) {
                    console_putc('\b');
                    line[--length] = 0;
                    continue;
                }
                console_left();
            }
            for (unsigned i = cursor; i < length; i++)
                line[i] = line[i + 1];
            length--;
            redraw(line, cursor, old_length, length, cursor);
        } else if (key >= 32 && key <= 126 && length + 1 < SHELL_LINE_SIZE) {
            for (unsigned i = length + 1; i > cursor; i--)
                line[i] = line[i - 1];
            line[cursor] = (char)key;
            length++;
            redraw(line, cursor, old_length, length, cursor + 1);
            cursor++;
        }
    }
}
