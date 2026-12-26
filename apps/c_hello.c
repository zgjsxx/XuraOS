#include "userlib.h"

int main(void) {
    const char *message = "Hello from a GCC-compiled C program!";
    return puts(message) == 0 ? 0 : 1;
}
