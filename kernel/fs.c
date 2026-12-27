#include "fs.h"
#include "disk.h"
#include "console.h"
#include "memory.h"

#define FS_START 256
#define SLOT_COUNT 15
#define BLOCK_SECTORS (FS_FILE_SIZE / 512)
#define FILE_KIND 1
#define DIR_KIND 2
#define MAGIC "XURAFS01"

struct entry {
    char name[23];
    u8 parent;
    u16 size;
    u8 kind, bank;
    u32 crc;
};

struct directory {
    char magic[8];
    u32 generation, crc;
    u8 reserved[16];
    struct entry entries[SLOT_COUNT];
};

_Static_assert(sizeof(struct entry) == 32 && sizeof(struct directory) == 512,
               "Filesystem directory must fit one sector");
_Static_assert(FS_START + 2 + SLOT_COUNT * 2 * BLOCK_SECTORS == FS_END_LBA,
               "Incorrect filesystem size");

extern const u8 hello_elf[], hello_elf_end[], pid_elf[], pid_elf_end[];
extern const u8 parent_elf[], parent_elf_end[], c_hello_elf[], c_hello_elf_end[];
extern const u8 c_file_elf[], c_file_elf_end[], c_message_txt[], c_message_txt_end[];
extern const u8 c_large_elf[], c_large_elf_end[];
extern const u8 user_shell_elf[], user_shell_elf_end[];
extern const u8 c_fork_elf[], c_fork_elf_end[];
extern const u8 c_args_elf[], c_args_elf_end[], c_exec_args_elf[], c_exec_args_elf_end[];
extern const u8 c_pipe_producer_elf[], c_pipe_producer_elf_end[];
extern const u8 c_pipe_consumer_elf[], c_pipe_consumer_elf_end[];
static struct directory directory;
static int live, mounted;
static unsigned active, cwd;
static u8 *file_buffer;
static const struct directory initial_directory = {.magic = MAGIC, .entries = {
    {.name = "hello.elf", .kind = FILE_KIND}, {.name = "pid.elf", .kind = FILE_KIND},
    {.name = "parent.elf", .kind = FILE_KIND}, {.name = "c_hello.elf", .kind = FILE_KIND},
    {.name = "c_file.elf", .kind = FILE_KIND}, {.name = "c_message.txt", .kind = FILE_KIND},
    {.name = "c_large.elf", .kind = FILE_KIND}, {.name = "shell.elf", .kind = FILE_KIND},
    {.name = "c_args.elf", .kind = FILE_KIND}, {.name = "c_exec_args.elf", .kind = FILE_KIND},
    {.name = "c_pipe_producer.elf", .kind = FILE_KIND}, {.name = "c_pipe_consumer.elf", .kind = FILE_KIND}
}};

static int valid_name(const char *name) {
    if (!*name || *name == '.')
        return 0;
    for (unsigned i = 0; i < sizeof(directory.entries[0].name); i++) {
        char c = name[i];
        if (!c)
            return 1;
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9') && c != '-' && c != '_' && c != '.')
            return 0;
    }
    return 0;
}

static int equal_name(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static u32 directory_crc(struct directory *dir) {
    u32 saved = dir->crc;
    dir->crc = 0;
    u32 crc = disk_crc((const u8 *)dir, sizeof(*dir));
    dir->crc = saved;
    return crc;
}

static int valid_directory(struct directory *dir) {
    if (!same_bytes((const u8 *)dir->magic, (const u8 *)MAGIC, 8) ||
        directory_crc(dir) != dir->crc)
        return 0;
    for (unsigned i = 0; i < SLOT_COUNT; i++) {
        const struct entry *e = &dir->entries[i];
        if (!e->kind)
            continue;
        if (!valid_name(e->name) || e->bank > 1 || e->size > FS_FILE_SIZE ||
            (e->kind != FILE_KIND && e->kind != DIR_KIND) || (e->kind == DIR_KIND && e->size))
            return 0;
        unsigned parent = e->parent;
        for (unsigned depth = 0; parent; depth++) {
            if (depth >= SLOT_COUNT || parent > SLOT_COUNT ||
                dir->entries[parent - 1].kind != DIR_KIND)
                return 0;
            parent = dir->entries[parent - 1].parent;
        }
        for (unsigned j = 0; j < i; j++) {
            const struct entry *other = &dir->entries[j];
            if (other->kind && other->parent == e->parent && equal_name(other->name, e->name))
                return 0;
        }
    }
    return 1;
}

static u32 file_lba(unsigned slot, unsigned bank) {
    return FS_START + 2 + (2 * slot + bank) * BLOCK_SECTORS;
}

/* Publish the next directory only after the new file data is durable. */
static int commit(struct directory *next) {
    next->generation = directory.generation + 1;
    next->crc = directory_crc(next);
    if (!write_verified(FS_START + (active ^ 1), (const u8 *)next)) {
        mounted = 0;
        return 0;
    }
    active ^= 1;
    directory = *next;
    return 1;
}

static int store(struct directory *next, unsigned slot, const u8 *data, unsigned size) {
    struct entry *e = &next->entries[slot];
    e->bank ^= 1;
    e->size = (u16)size;
    e->crc = disk_crc(data, size);
    u32 lba = file_lba(slot, e->bank);
    for (unsigned offset = 0; offset < size; offset += 512) {
        u8 sector[512] = {0};
        for (unsigned i = 0; i < 512 && offset + i < size; i++)
            sector[i] = data[offset + i];
        if (!write_verified(lba++, sector))
            return 0;
    }
    return 1;
}

static int initialize(void) {
    u8 sector[512];
    for (u32 lba = FS_START; lba < FS_END_LBA; lba++) {
        if (!ata_read(lba, sector) || !blank_sector(sector))
            return 0;
    }
    struct directory initial = initial_directory;
    return store(&initial, 0, hello_elf, (unsigned)((u64)hello_elf_end - (u64)hello_elf)) &&
           store(&initial, 1, pid_elf, (unsigned)((u64)pid_elf_end - (u64)pid_elf)) &&
           store(&initial, 2, parent_elf, (unsigned)((u64)parent_elf_end - (u64)parent_elf)) &&
           store(&initial, 3, c_hello_elf, (unsigned)((u64)c_hello_elf_end - (u64)c_hello_elf)) &&
           store(&initial, 4, c_file_elf, (unsigned)((u64)c_file_elf_end - (u64)c_file_elf)) &&
           store(&initial, 5, c_message_txt, (unsigned)((u64)c_message_txt_end - (u64)c_message_txt)) &&
           store(&initial, 6, c_large_elf, (unsigned)((u64)c_large_elf_end - (u64)c_large_elf)) &&
           store(&initial, 7, user_shell_elf, (unsigned)((u64)user_shell_elf_end - (u64)user_shell_elf)) &&
           store(&initial, 8, c_args_elf, (unsigned)((u64)c_args_elf_end - (u64)c_args_elf)) &&
           store(&initial, 9, c_exec_args_elf, (unsigned)((u64)c_exec_args_elf_end - (u64)c_exec_args_elf)) &&
           store(&initial, 10, c_pipe_producer_elf, (unsigned)((u64)c_pipe_producer_elf_end - (u64)c_pipe_producer_elf)) &&
           store(&initial, 11, c_pipe_consumer_elf, (unsigned)((u64)c_pipe_consumer_elf_end - (u64)c_pipe_consumer_elf)) &&
           commit(&initial) && commit(&initial);
}

void fs_mount(u32 drive) {
    if (!file_buffer)
        file_buffer = kmalloc(FS_FILE_SIZE + 1);
    if (!file_buffer) {
        print("XuraFS memory unavailable.\n");
        return;
    }
    live = drive < 0x80;
    if (live) {
        directory = initial_directory;
        return;
    }
    struct directory copies[2];
    if (drive != 0x80 || ata_identify() < FS_END_LBA ||
        !ata_read(FS_START, (u8 *)&copies[0]) || !ata_read(FS_START + 1, (u8 *)&copies[1]))
        goto unavailable;
    int first = valid_directory(&copies[0]);
    int second = valid_directory(&copies[1]);
    if (first || second) {
        active = !first || (second && (int)(copies[1].generation - copies[0].generation) > 0);
        directory = copies[active];
    } else if (!initialize())
        goto unavailable;
    mounted = 1;
    print("XuraFS ready. Type 'ls' to list files.\n");
    return;
unavailable:
    print("XuraFS unavailable. Check disk or filesystem layout.\n");
}

/* A missing final component can be created. All intermediate components
   must be directories. Root is 0, and directory slots are numbered 1..15. */
static int resolve(const char *path, char *name, unsigned *parent) {
    *parent = *path == '/' ? 0 : cwd;
    while (*path) {
        if (*path == '/') {
            path++;
            continue;
        }
        unsigned len = 0;
        while (*path && *path != '/') {
            if (len >= sizeof(directory.entries[0].name) - 1)
                return -1;
            name[len++] = *path++;
        }
        name[len] = 0;
        if (equal_name(name, "."))
            continue;
        if (equal_name(name, "..")) {
            if (*parent)
                *parent = directory.entries[*parent - 1].parent;
            continue;
        }
        if (!valid_name(name))
            return -1;
        unsigned id = 0;
        for (unsigned i = 0; i < SLOT_COUNT; i++) {
            const struct entry *e = &directory.entries[i];
            if (e->kind && e->parent == *parent && equal_name(e->name, name)) {
                id = i + 1;
                break;
            }
        }
        if (!*path)
            return id ? (int)id : -2;
        if (!id || directory.entries[id - 1].kind != DIR_KIND)
            return -1;
        *parent = id;
    }
    return (int)*parent;
}

static void print_path(void) {
    unsigned chain[SLOT_COUNT];
    unsigned count = 0;
    for (unsigned id = cwd; id; id = directory.entries[id - 1].parent)
        chain[count++] = id;
    print("/");
    while (count) {
        print(directory.entries[chain[--count] - 1].name);
        if (count)
            print("/");
    }
}

void fs_prompt(void) {
    print("xura");
    if (cwd) {
        print(":");
        print_path();
    }
    print("> ");
}

static int read_id(unsigned id, u8 *buffer, int report) {
    if (id == 0 || id > SLOT_COUNT || directory.entries[id - 1].kind != FILE_KIND)
        return -1;
    if (live) {
        const u8 *start = id == 1 ? hello_elf : id == 2 ? pid_elf :
                          id == 3 ? parent_elf : id == 4 ? c_hello_elf :
                          id == 5 ? c_file_elf : id == 6 ? c_message_txt :
                          id == 7 ? c_large_elf : id == 8 ? user_shell_elf :
                          id == 9 ? c_args_elf : id == 10 ? c_exec_args_elf :
                          id == 11 ? c_pipe_producer_elf : c_pipe_consumer_elf;
        const u8 *end = id == 1 ? hello_elf_end : id == 2 ? pid_elf_end :
                        id == 3 ? parent_elf_end : id == 4 ? c_hello_elf_end :
                        id == 5 ? c_file_elf_end : id == 6 ? c_message_txt_end :
                        id == 7 ? c_large_elf_end : id == 8 ? user_shell_elf_end :
                        id == 9 ? c_args_elf_end : id == 10 ? c_exec_args_elf_end :
                        id == 11 ? c_pipe_producer_elf_end : c_pipe_consumer_elf_end;
        unsigned size = (unsigned)((u64)end - (u64)start);
        for (unsigned i = 0; i < size; i++)
            buffer[i] = start[i];
        return (int)size;
    }
    const struct entry *e = &directory.entries[id - 1];
    u32 lba = file_lba(id - 1, e->bank);
    for (unsigned offset = 0; offset < e->size; offset += 512)
        if (!ata_read(lba++, buffer + offset))
            goto bad_file;
    if (e->crc != disk_crc(buffer, e->size))
        goto bad_file;
    return e->size;
bad_file:
    if (report)
        print("File read or checksum failed.\n");
    return -1;
}

int fs_file_id(const char *path) {
    char name[23];
    unsigned parent;
    int id = resolve(path, name, &parent);
    return id > 0 && directory.entries[id - 1].kind == FILE_KIND ? id : -1;
}

int fs_read(const char *path, u8 *buffer, int report) {
    if (!live && !mounted) {
        if (report)
            print("XuraFS unavailable.\n");
        return -1;
    }
    char name[23];
    unsigned parent;
    int id = resolve(path, name, &parent);
    if (id <= 0 || directory.entries[id - 1].kind != FILE_KIND) {
        if (report)
            print("File not found.\n");
        return -1;
    }
    return read_id((unsigned)id, buffer, report);
}

int fs_read_at(const char *path, u8 *buffer, unsigned offset, unsigned size) {
    if (size == 0)
        return 0;
    int length = fs_read(path, file_buffer, 0);
    if (length < 0 || offset >= (unsigned)length)
        return 0;
    unsigned count = (unsigned)length - offset;
    if (count > size)
        count = size;
    for (unsigned i = 0; i < count; i++)
        buffer[i] = file_buffer[offset + i];
    return (int)count;
}

int fs_read_id_at(unsigned id, u8 *buffer, unsigned offset, unsigned size) {
    if (!size)
        return 0;
    int length = read_id(id, file_buffer, 0);
    if (length < 0 || offset >= (unsigned)length)
        return 0;
    unsigned count = (unsigned)length - offset;
    if (count > size)
        count = size;
    for (unsigned i = 0; i < count; i++)
        buffer[i] = file_buffer[offset + i];
    return (int)count;
}

int fs_write_id_at(unsigned id, const u8 *buffer, unsigned offset, unsigned size) {
    if (live || !mounted || id == 0 || id > SLOT_COUNT || !size ||
        offset > FS_FILE_SIZE || size > FS_FILE_SIZE - offset ||
        directory.entries[id - 1].kind != FILE_KIND)
        return -1;
    int length = read_id(id, file_buffer, 0);
    if (length < 0 || offset > (unsigned)length)
        return -1;
    unsigned end = offset + size;
    if (end > (unsigned)length)
        length = (int)end;
    for (unsigned i = 0; i < size; i++)
        file_buffer[offset + i] = buffer[i];
    struct directory next = directory;
    if (!store(&next, id - 1, file_buffer, (unsigned)length) || !commit(&next))
        return -1;
    return (int)size;
}

static void list(unsigned parent) {
    for (unsigned i = 0; i < SLOT_COUNT; i++) {
        const struct entry *e = &directory.entries[i];
        if (!e->kind || e->parent != parent)
            continue;
        print(e->name);
        if (e->kind == DIR_KIND)
            print("/");
        else {
            print("  ");
            print_number(e->size);
            print(" B");
        }
        print("\n");
    }
}

static void show_file(const char *path) {
    int size = fs_read(path, file_buffer, 1);
    if (size < 0)
        return;
    for (int i = 0; i < size; i++) {
        if (file_buffer[i] != '\n' && (file_buffer[i] < 32 || file_buffer[i] > 126)) {
            print("Binary file.\n");
            return;
        }
    }
    file_buffer[size] = 0;
    print((const char *)file_buffer);
    if (!size || file_buffer[size - 1] != '\n')
        print("\n");
}

static void change(const char *path, const u8 *data, unsigned size, int remove) {
    char name[23];
    unsigned parent;
    int id = resolve(path, name, &parent);
    struct directory next = directory;
    if (remove) {
        if (id <= 0 || equal_name(name, ".") || equal_name(name, "..")) {
            print("Path not found.\n");
            return;
        }
        if ((unsigned)id == cwd) {
            print("Directory in use.\n");
            return;
        }
        for (unsigned i = 0; i < SLOT_COUNT; i++) {
            if (next.entries[i].kind && next.entries[i].parent == id) {
                print("Directory not empty.\n");
                return;
            }
        }
        next.entries[id - 1] = (struct entry){0};
    } else {
        if (id == -2) {
            for (unsigned i = 0; i < SLOT_COUNT; i++) {
                if (!next.entries[i].kind) {
                    id = (int)i + 1;
                    break;
                }
            }
            if (id == -2) {
                print("Directory table full.\n");
                return;
            }
            struct entry *e = &next.entries[id - 1];
            *e = (struct entry){.parent = (u8)parent, .kind = data ? FILE_KIND : DIR_KIND};
            for (unsigned i = 0; name[i]; i++)
                e->name[i] = name[i];
        } else if (id <= 0) {
            print("Invalid path or missing parent.\n");
            return;
        } else if (!data || next.entries[id - 1].kind != FILE_KIND) {
            print("Path already exists.\n");
            return;
        }
        if (data && !store(&next, (unsigned)id - 1, data, size)) {
            print("File write failed.\n");
            return;
        }
    }
    print(commit(&next) ? "OK\n" : "Directory write failed.\n");
}

static int writable(void) {
    if (live)
        print("Live ISO is read-only. Boot from disk to write files.\n");
    else if (!mounted)
        print("XuraFS unavailable.\n");
    return mounted;
}

void fs_echo(char *text) {
    char *end = text;
    char quote = 0;
    while (*end) {
        if (quote) {
            if (*end == quote)
                quote = 0;
        } else if (*end == '"' || *end == '\'')
            quote = *end;
        else if (*end == '>')
            break;
        end++;
    }
    char *path = end;
    int append = 0;
    if (*path) {
        *path++ = 0;
        if (*path == '>') {
            append = 1;
            path++;
        }
        while (*path == ' ')
            path++;
        char *last = path;
        while (*last)
            last++;
        while (last > path && last[-1] == ' ')
            *--last = 0;
        if (!*path || !writable()) {
            if (!*path)
                print("Missing output path.\n");
            return;
        }
        while (end > text && end[-1] == ' ')
            *--end = 0;
    }
    if (end - text >= 2 && (*text == '"' || *text == '\'') && end[-1] == *text) {
        text++;
        *--end = 0;
    }
    if (!*path) {
        print(text);
        print("\n");
        return;
    }
    unsigned size = 0;
    if (append) {
        char name[23];
        unsigned parent;
        int id = resolve(path, name, &parent);
        if (id > 0) {
            int previous = fs_read(path, file_buffer, 1);
            if (previous < 0)
                return;
            size = (unsigned)previous;
        }
    }
    if (size + (unsigned)(end - text) + 1 > FS_FILE_SIZE) {
        print("File too large.\n");
        return;
    }
    while (text < end)
        file_buffer[size++] = (u8)*text++;
    file_buffer[size++] = '\n';
    change(path, file_buffer, size, 0);
}

int fs_command(char *line) {
    char *path = line;
    while (*path && *path != ' ')
        path++;
    if (*path)
        *path++ = 0;
    int ls = equal_name(line, "ls");
    int cat = equal_name(line, "cat");
    int write = equal_name(line, "write");
    int rm = equal_name(line, "rm");
    int cd = equal_name(line, "cd");
    int cp = equal_name(line, "cp");
    int pwd = equal_name(line, "pwd");
    if (!ls && !cat && !write && !rm && !cd && !cp && !pwd && !equal_name(line, "mkdir"))
        return 0;
    while (*path == ' ')
        path++;
    if (pwd) {
        print_path();
        print("\n");
    } else if (cat)
        show_file(path);
    else if (ls || cd) {
        if (!live && !mounted) {
            print("XuraFS unavailable.\n");
            return 1;
        }
        char name[23];
        unsigned parent;
        int id = resolve(cd && !*path ? "/" : path, name, &parent);
        if (id < 0 || (id && directory.entries[id - 1].kind != DIR_KIND))
            print("Directory not found.\n");
        else if (cd)
            cwd = (unsigned)id;
        else if (live)
            print("hello.elf\npid.elf\nparent.elf\nc_hello.elf\nc_file.elf\nc_message.txt\nc_large.elf\n");
        else
            list((unsigned)id);
    } else if (!writable())
        return 1;
    else if (write || cp) {
        char *text = path;
        while (*text && *text != ' ')
            text++;
        if (!*text)
            print(write ? "Usage: write <path> <text>\n" : "Usage: cp <source> <destination>\n");
        else {
            *text++ = 0;
            if (write) {
                unsigned size = 0;
                while (text[size])
                    size++;
                change(path, (const u8 *)text, size, 0);
            } else {
                while (*text == ' ')
                    text++;
                int size = fs_read(path, file_buffer, 1);
                if (size >= 0)
                    change(text, file_buffer, (unsigned)size, 0);
            }
        }
    } else
        change(path, 0, 0, rm);
    return 1;
}
