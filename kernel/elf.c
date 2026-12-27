#include "elf.h"
#include "memory.h"

struct elf_header {
    u8 ident[16];
    u16 type, machine;
    u32 version;
    u64 entry, phoff, shoff;
    u32 flags;
    u16 ehsize, phsize, phnum, shsize, shnum, shstrndx;
} __attribute__((packed));

struct program_header {
    u32 type, flags;
    u64 offset, address, physical, filesz, memsz, align;
} __attribute__((packed));

_Static_assert(sizeof(struct elf_header) == 64, "ELF64 header");
_Static_assert(sizeof(struct program_header) == 56, "ELF64 program header");

/* Validate static ELF64 load segments before the memory manager copies them. */
int elf_parse(const u8 *file, u64 size, struct executable *image) {
    if (size < sizeof(struct elf_header))
        return 0;
    const struct elf_header *h = (const struct elf_header *)file;
    if (h->ident[0] != 0x7f || h->ident[1] != 'E' || h->ident[2] != 'L' ||
        h->ident[3] != 'F' || h->ident[4] != 2 || h->ident[5] != 1 ||
        h->ident[6] != 1 || h->type != 2 || h->machine != 62 || h->version != 1 ||
        h->ehsize != sizeof(*h) || h->phsize != sizeof(struct program_header) ||
        !h->phnum || h->phnum > 2 || h->phoff < sizeof(*h) || h->phoff > size ||
        h->phnum * sizeof(struct program_header) > size - h->phoff)
        return 0;
    *image = (struct executable){.entry = h->entry};
    const struct program_header *ph = (const struct program_header *)(file + h->phoff);
    for (unsigned i = 0; i < h->phnum; i++) {
        const struct program_header *p = &ph[i];
        if (p->type != 1 || !p->memsz || p->memsz > EXECUTABLE_SEGMENTS * PAGE_SIZE ||
            p->filesz > p->memsz || p->offset > size || p->filesz > size - p->offset ||
            p->address < USER_BASE || (p->address & (PAGE_SIZE - 1)) ||
            (p->align > 1 && ((p->align & (p->align - 1)) ||
                              ((p->offset ^ p->address) & (p->align - 1))))) {
            return 0;
        }
        if (image->count >= EXECUTABLE_SEGMENTS || p->address + p->memsz < p->address ||
            p->address + p->memsz > USER_STACK_TOP)
            return 0;
        struct executable_segment *segment = &image->segments[image->count++];
        segment->data = file + p->offset;
        segment->address = p->address;
        segment->filesz = p->filesz;
        segment->memsz = p->memsz;
        segment->flags = p->flags;
    }
    if (h->entry < USER_BASE || h->entry >= USER_STACK_TOP) {
        return 0;
    }
    for (unsigned i = 0; i < image->count; i++)
        if (h->entry >= image->segments[i].address &&
            h->entry - image->segments[i].address < image->segments[i].memsz)
            return 1;
    return 0;
}
