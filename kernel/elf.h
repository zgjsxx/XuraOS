#ifndef XURA_ELF_H
#define XURA_ELF_H
#include "types.h"

#define EXECUTABLE_SEGMENTS 8
struct executable_segment {
    const u8 *data;
    u64 address, filesz, memsz, flags;
};
struct executable {
    struct executable_segment segments[EXECUTABLE_SEGMENTS];
    unsigned count;
    u64 entry;
};

int elf_parse(const u8 *file, u64 size, struct executable *image);
#endif
