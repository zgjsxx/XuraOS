#include "userlib.h"

int main(void) {
    char buffer[128];
    int fd = open("/c_message.txt", 0);
    if (fd < 0)
        return 1;
    long long count = read(fd, buffer, sizeof(buffer));
    if (count < 0)
        return 1;
    if (fd_write(1, buffer, (usize)count) != count)
        return 1;
    exit(0);
    return 0;
}
