#ifndef XURA_ELF_H
#define XURA_ELF_H
#include "types.h"

struct executable {
    const u8 *code, *data;
    u64 code_size, data_size, entry;
};

int elf_parse(const u8 *file, u64 size, struct executable *image);
#endif
