#include "types.h"
#include "io.h"
#include "console.h"
#include "interrupts.h"
#include "memory.h"
#include "tasks.h"
#include "fs.h"
#include "disk.h"
#include "shell.h"

#define KERNEL_SECTORS 127
#define EXTENSION_LBA 128
#define PAYLOAD_SECTORS (KERNEL_SECTORS + 1)
#define NOTE_SECTOR 65
#define MARKER_OFFSET 440
#define COM1 0x3f8
static volatile u16 *const vga = (volatile u16 *)0xb8000;
static unsigned row, column;
static u32 boot_drive;
static volatile u8 serial_input[256];
static volatile u8 serial_head, serial_tail;
static int serial_available;

static void serial_init(void) {
    outb(COM1 + 7, 0x5a);
    if (inb(COM1 + 7) != 0x5a)
        return;
    outb(COM1 + 7, 0xa5);
    if (inb(COM1 + 7) != 0xa5)
        return;
    serial_available = 1;
    outb(COM1 + 1, 0);
    outb(COM1 + 3, 0x80);
    outb(COM1, 1);
    outb(COM1 + 1, 0);
    outb(COM1 + 3, 3);
    outb(COM1 + 2, 0xc7);
    outb(COM1 + 4, 0x0b);
}

void console_poll_input(void) {
    if (!serial_available)
        return;
    /* The shell and timer IRQ both drain the UART into the same ring.
       Only one producer may update the head at a time. */
    u64 flags = irq_save();
    while (inb(COM1 + 5) & 1) {
        u8 c = inb(COM1);
        u8 next = (u8)(serial_head + 1);
        if (next != serial_tail) {
            serial_input[serial_head] = c;
            serial_head = next;
        }
    }
    irq_restore(flags);
}

static void serial_put(char c) {
    if (!serial_available)
        return;
    for (u32 i = 0; i < 100000; i++) {
        console_poll_input();
        if (inb(COM1 + 5) & 0x20) {
            outb(COM1, (u8)c);
            return;
        }
    }
}

static void update_cursor(void) {
    u16 position = (u16)(row * 80 + column);
    outb(0x3d4, 14);
    outb(0x3d5, (u8)(position >> 8));
    outb(0x3d4, 15);
    outb(0x3d5, (u8)position);
}

static void clear(void) {
    for (unsigned i = 0; i < 80 * 25; i++)
        vga[i] = 0x0720;
    row = column = 0;
    update_cursor();
}

void console_left(void) {
    if (column)
        column--;
    else if (row) {
        row--;
        column = 79;
    }
    serial_put('\b');
    update_cursor();
}

void console_putc(char c) {
    if (c == '\n') {
        serial_put('\r');
        serial_put('\n');
        column = 0;
        row++;
    } else if (c == '\b') {
        console_left();
        vga[row * 80 + column] = 0x0720;
        serial_put(' ');
        serial_put('\b');
    } else {
        serial_put(c);
        vga[row * 80 + column] = 0x0700 | (u8)c;
        if (++column == 80) {
            column = 0;
            row++;
        }
    }
    if (row == 25) {
        for (unsigned i = 0; i < 24 * 80; i++)
            vga[i] = vga[i + 80];
        for (unsigned i = 24 * 80; i < 25 * 80; i++)
            vga[i] = 0x0720;
        row = 24;
    }
    update_cursor();
}

void print(const char *text) {
    while (*text)
        console_putc(*text++);
}

void print_number(u64 n) {
    char digits[20];
    unsigned count = 0;
    do {
        digits[count++] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    while (count)
        console_putc(digits[--count]);
}

void print_hex(u64 number) {
    static const char digits[] = "0123456789abcdef";
    print("0x");
    for (int shift = 60; shift >= 0; shift -= 4)
        console_putc(digits[(number >> shift) & 0xf]);
}

static int equal(const char *first, const char *second) {
    while (*first && *first == *second) {
        first++;
        second++;
    }
    return *first == *second;
}

static int starts_with(const char *text, const char *prefix) {
    while (*prefix) {
        if (*text++ != *prefix++)
            return 0;
    }
    return 1;
}

static char *shell_command(char *line) __attribute__((unused));
static char *shell_command(char *line) {
    while (*line == ' ')
        line++;
    /* Preserve the literal text supplied to echo, note and write. */
    if (!starts_with(line, "echo ") && !starts_with(line, "note ") &&
        !starts_with(line, "write ")) {
        char *end = line;
        while (*end)
            end++;
        while (end > line && end[-1] == ' ')
            *--end = 0;
    }
    return line;
}

static int serial_key(u8 c) {
    static u8 escape, serial_cr;
    if (c == '\n' && serial_cr) {
        serial_cr = 0;
        return 0;
    }
    serial_cr = c == '\r';
    if (c == 27) {
        escape = 1;
        return 0;
    }
    if (escape == 1 && (c == '[' || c == 'O')) {
        escape = 2;
        return 0;
    }
    if (escape == 2 && (c == '1' || c == '3' || c == '4')) {
        escape = c;
        return 0;
    }
    if (escape) {
        u8 sequence = escape;
        escape = 0;
        if (sequence == 2) {
            if (c == 'A') return KEY_UP;
            if (c == 'B') return KEY_DOWN;
            if (c == 'C') return KEY_RIGHT;
            if (c == 'D') return KEY_LEFT;
            if (c == 'H') return KEY_HOME;
            if (c == 'F') return KEY_END;
        } else if (c == '~') {
            if (sequence == '1') return KEY_HOME;
            if (sequence == '3') return KEY_DELETE;
            if (sequence == '4') return KEY_END;
        }
        return 0;
    }
    return c == '\r' ? '\n' : c == 127 ? '\b' : c;
}

int console_key(void) {
    static const char keys[128] = {
        [2]='1', [3]='2', [4]='3', [5]='4', [6]='5', [7]='6',
        [8]='7', [9]='8', [10]='9', [11]='0', [12]='-', [13]='=',
        [14]='\b', [16]='q', [17]='w', [18]='e', [19]='r', [20]='t',
        [21]='y', [22]='u', [23]='i', [24]='o', [25]='p', [26]='[',
        [27]=']', [28]='\n', [30]='a', [31]='s', [32]='d', [33]='f',
        [34]='g', [35]='h', [36]='j', [37]='k', [38]='l', [39]=';',
        [40]='\'', [41]='`', [43]='\\', [44]='z', [45]='x', [46]='c',
        [47]='v', [48]='b', [49]='n', [50]='m', [51]=',', [52]='.',
        [53]='/', [57]=' '
    };
    static const char shifted[128] = {
        [2]='!', [3]='@', [4]='#', [5]='$', [6]='%', [7]='^',
        [8]='&', [9]='*', [10]='(', [11]=')', [12]='_', [13]='+',
        [26]='{', [27]='}', [39]=':', [40]='"', [41]='~', [43]='|',
        [51]='<', [52]='>', [53]='?'
    };
    static u8 shifts, caps, extended, control;
    console_poll_input();
    if (serial_tail != serial_head)
        return serial_key(serial_input[serial_tail++]);
    int scancode;
    if (interrupts_keyboard_active()) {
        scancode = interrupts_keyboard_read();
        if (!scancode)
            return 0;
    } else {
        if (!(inb(0x64) & 1))
            return 0;
        scancode = inb(0x60);
    }
    u8 code = (u8)scancode;
    if (code == 0xe0 || code == 0xe1) {
        extended = code;
        return 0;
    }
    if (code == 29 || code == 157) {
        control = code == 29;
        extended = 0;
        return 0;
    }
    if (extended) {
        u8 prefix = extended;
        extended = 0;
        if (prefix == 0xe0) {
            if (code == 0x48) return KEY_UP;
            if (code == 0x50) return KEY_DOWN;
            if (code == 0x4b) return KEY_LEFT;
            if (code == 0x4d) return KEY_RIGHT;
            if (code == 0x47) return KEY_HOME;
            if (code == 0x4f) return KEY_END;
            if (code == 0x53) return KEY_DELETE;
        }
        return 0;
    }
    if (code == 42 || code == 54) {
        shifts |= code == 42 ? 1 : 2;
        return 0;
    }
    if (code == 170 || code == 182) {
        shifts &= (u8)~(code == 170 ? 1 : 2);
        return 0;
    }
    if (code == 58) {
        caps ^= 1;
        return 0;
    }
    if (code & 0x80)
        return 0;
    char c = keys[code];
    if (control && (c == 'c' || c == 'u'))
        return c - 'a' + 1;
    if (c >= 'a' && c <= 'z' && (!!shifts != caps))
        c = (char)(c - 'a' + 'A');
    else if (shifts && shifted[code])
        c = shifted[code];
    return c;
}

/* Installation confirmations never use shell history. */
static void read_confirmation(char *buffer, unsigned capacity) {
    unsigned length = 0;
    for (;;) {
        int c = console_key();
        if (c == 3) {
            buffer[0] = 0;
            print("^C\n");
            return;
        }
        if (c == '\n') {
            buffer[length] = 0;
            console_putc('\n');
            return;
        }
        if (c == '\b' && length) {
            length--;
            console_putc('\b');
        } else if (c >= 32 && c <= 126 && length + 1 < capacity) {
            buffer[length++] = (char)c;
            console_putc((char)c);
        }
        if (!c)
            task_sleep(1);
    }
}

/* The marker alone is insufficient: also check both boot stages against
   the current image or the published legacy layouts, before any writes. */
static int known_loader(const u8 *disk, const u8 *payload) {
    const unsigned size = 3 * 512;
    if (same_bytes(disk, payload, size))
        return 1;
    u32 crc = disk_crc(disk, size);
    return crc == 0xee12929au ||  /* 0.1.0, 32-bit */
           crc == 0x0e2887adu ||  /* 0.2.0, 64-bit */
           crc == 0x50fc90f1u;    /* 0.3.0 through 0.6.0 */
}

/* The preserved image is contiguous in RAM but skips disk LBAs 65..127. */
static u32 disk_lba(u32 index) {
    return index < NOTE_SECTOR ? index : EXTENSION_LBA + index - NOTE_SECTOR;
}

static void reinstall(const u8 *payload, u32 capacity) {
    u8 *backup = kmalloc(PAYLOAD_SECTORS * 512);
    if (!backup) {
        print("Insufficient memory for reinstall.\n");
        return;
    }
    for (u32 lba = 0; lba < PAYLOAD_SECTORS; lba++) {
        if (!ata_read(disk_lba(lba), backup + lba * 512)) {
            print("Cannot read target disk.\n");
            goto done;
        }
    }
    if (!known_loader(backup, payload)) {
        print("Unrecognized XuraOS boot layout. Reinstallation refused.\n");
        goto done;
    }
    if (!same_bytes(backup, payload, 3 * 512)) {
        for (u32 i = NOTE_SECTOR; i < PAYLOAD_SECTORS; i++) {
            if (!blank_sector(backup + i * 512)) {
                print("Kernel extension area contains data. Reinstallation refused.\n");
                goto done;
            }
        }
    }
    print("XuraOS detected on primary IDE disk, ");
    print_number(capacity / 2048);
    print(" MiB.\n");
    print("Replace sectors 0-64 and 128-190. Keep the note at sector 65.\n");
    print("Type REINSTALL to continue: ");
    char answer[16];
    read_confirmation(answer, sizeof(answer));
    if (!equal(answer, "REINSTALL")) {
        print("Reinstallation cancelled.\n");
        goto done;
    }
    /* Write the boot sector last. Restore attempted sectors on I/O errors
       while the original image is still available in RAM. */
    for (u32 step = 1; step <= PAYLOAD_SECTORS; step++) {
        u32 lba = step % PAYLOAD_SECTORS;
        if (write_verified(disk_lba(lba), payload + lba * 512))
            continue;
        int restored = 1;
        for (u32 previous = 1; previous <= step; previous++) {
            u32 target = previous % PAYLOAD_SECTORS;
            if (!write_verified(disk_lba(target), backup + target * 512))
                restored = 0;
        }
        print(restored ? "Reinstallation failed. Original system restored.\n"
                       : "Reinstallation failed. Disk recovery incomplete.\n");
        goto done;
    }
    print("Reinstallation complete. Detach the ISO and boot the IDE disk.\n");
done:
    kfree(backup);
}

static void install(void) __attribute__((unused));
static void install(void) {
    const u8 *payload = (const u8 *)0x20000;
    u8 sector[512];
    char answer[16];
    if (boot_drive >= 0x80) {
        print("Already running from a hard disk.\n");
        return;
    }
    u32 capacity = ata_identify();
    if (capacity < FS_END_LBA) {
        print("No supported primary IDE disk found.\n");
        return;
    }
    if (!ata_read(0, sector)) {
        print("Cannot read target disk.\n");
        return;
    }
    if (same_bytes(sector + MARKER_OFFSET, payload + MARKER_OFFSET, 8)) {
        reinstall(payload, capacity);
        return;
    }
    if (!blank_sector(sector)) {
        print("Target disk is not blank. Installation refused.\n");
        return;
    }
    for (u32 i = 1; i <= PAYLOAD_SECTORS; i++) {
        u32 lba = i == PAYLOAD_SECTORS ? NOTE_SECTOR : disk_lba(i);
        if (!ata_read(lba, sector)) {
            print("Cannot read target disk.\n");
            return;
        }
        if (!blank_sector(sector) &&
            (lba == NOTE_SECTOR || !same_bytes(sector, payload + i * 512, 512))) {
            print("Target install area contains data. Installation refused.\n");
            return;
        }
    }
    print("Install to primary IDE disk, ");
    print_number(capacity / 2048);
    print(" MiB. This writes sectors 0-65 and 128-190.\n");
    print("Type YES to continue: ");
    read_confirmation(answer, sizeof(answer));
    if (!equal(answer, "YES")) {
        print("Installation cancelled.\n");
        return;
    }
    for (u32 lba = 1; lba < PAYLOAD_SECTORS; lba++) {
        const u8 *source = payload + lba * 512;
        if (!write_verified(disk_lba(lba), source)) {
            print("Kernel write or verification failed. Disk is not bootable.\n");
            return;
        }
    }
    for (unsigned i = 0; i < 512; i++)
        sector[i] = 0;
    if (!ata_write(NOTE_SECTOR, sector) || !write_verified(0, payload)) {
        print("Boot installation failed.\n");
        return;
    }
    print("Installation complete. Detach the ISO and boot the IDE disk.\n");
}

static void note(const char *value) __attribute__((unused));
static void note(const char *value) {
    u8 sector[512];
    if (boot_drive != 0x80 || ata_identify() <= NOTE_SECTOR ||
        !ata_read(0, sector) ||
        !same_bytes(sector + MARKER_OFFSET, (const u8 *)"XURAOS01", 8)) {
        print("Notes are available after booting an installed primary IDE disk.\n");
        return;
    }
    if (value) {
        unsigned i = 0;
        while (*value && i < 511)
            sector[i++] = (u8)*value++;
        while (i < 512)
            sector[i++] = 0;
        print(ata_write(NOTE_SECTOR, sector) ? "Note saved.\n" : "Note write failed.\n");
    } else if (ata_read(NOTE_SECTOR, sector)) {
        for (unsigned i = 0; i < 512 && sector[i]; i++) {
            if (sector[i] >= 32 && sector[i] <= 126)
                console_putc((char)sector[i]);
        }
        console_putc('\n');
    } else {
        print("Note read failed.\n");
    }
}

static void help(void) __attribute__((unused));
static void help(void) {
    print("help  version  clear  history  pwd  cd [path]  ls [path]\n");
    print("echo <text>     Print text, or use > and >> to write files\n");
    print("disk            Detect primary IDE storage\n");
    print("install         Install or reinstall XuraOS on the primary IDE disk\n");
    print("note [text]     Read or save a persistent note\n");
    print("irq             Show timer and keyboard interrupt counts\n");
    print("uptime          Show time since boot\n");
    print("mem             Show physical memory statistics\n");
    print("memmap          Show the BIOS E820 memory map\n");
    print("memtest         Test PMM, VMM and the kernel heap\n");
    print("tasks           List kernel tasks and CPU ticks\n");
    print("spawn           Start a background demo task\n");
    print("tasktest        Test preemption, sleep and task cleanup\n");
    print("Up/Down: history   Left/Right: edit   Ctrl+C: cancel input\n");
    print("cp <src> <dst>  Copy a file\n");
    print("mkdir <path>    Create a directory\n");
    print("write <path> <text>  Save a text file\n");
    print("cat <path>      Read a text file\n");
    print("rm <path>       Remove a file or empty directory\n");
    print("run [path]      Run an ELF64 program (default: hello.elf)\n");
    print("./program       Run a file in the current directory\n");
    print("usertest        Test user isolation and system calls\n");
    print("proctest        Test process creation, waiting and cleanup\n");
    print("break           Test a recoverable breakpoint exception\n");
    print("fault <kind>    Test a fatal exception (divide, ud, page)\n");
    print("reboot          Restart the PC\n");
    print("shutdown        Power off a QEMU PC\n");
}

void kernel_main(u32 drive) {
    boot_drive = drive;
    serial_init();
    clear();
    interrupts_init();
    print("XuraOS 0.12.0 | x86-64\n");
    print(drive < 0x80 ? "Live ISO session\n" : "Installed disk session\n");
    print(interrupts_keyboard_active() ? "Interrupts ready: PIT and PS/2 keyboard\n"
                                       : "Interrupts ready: PIT; keyboard polling fallback\n");
    if (!memory_init()) {
        print("System halted. Reset the machine to restart.\n");
        for (;;)
            __asm__ volatile ("cli; hlt");
    }
    print("Memory ready: PMM, VMM and kernel heap\n");
    tasks_init();
    print("Scheduler ready: round robin, 5 ticks\n");
    print("User mode ready: Ring 3 and int 0x81\n");
    fs_mount(drive);
    print("Type 'help' for commands.\n\n");
    user_run("/shell.elf");
    print("User Shell exited. System halted.\n");
    for (;;)
        __asm__ volatile ("cli; hlt");
    /* The old Ring 0 shell loop remains below for reference during migration. */
    /*
    for (;;) {
        fs_prompt();
        shell_read(input);
        char *line = shell_command(input);
        if (equal(line, "help"))
            help();
        else if (equal(line, "version"))
            print("XuraOS 0.12.0 (x86-64 long mode)\n");
        else if (equal(line, "clear"))
            clear();
        else if (equal(line, "history"))
            shell_history();
        else if (equal(line, "echo"))
            print("\n");
        else if (starts_with(line, "echo ")) {
            if (disk_try_lock()) {
                fs_echo(line + 5);
                disk_unlock();
            }
        }
        else if (equal(line, "disk")) {
            if (!disk_try_lock())
                continue;
            u32 capacity = ata_identify();
            disk_unlock();
            if (capacity) {
                print("Primary IDE disk: ");
                print_number(capacity / 2048);
                print(" MiB\n");
            } else
                print("No primary IDE disk.\n");
        } else if (equal(line, "install")) {
            if (disk_try_lock()) {
                install();
                disk_unlock();
            }
        } else if (equal(line, "note") || starts_with(line, "note ")) {
            if (disk_try_lock()) {
                note(line[4] ? line + 5 : 0);
                disk_unlock();
            }
        }
        else if (equal(line, "irq")) {
            print("IRQ0 timer ticks: ");
            print_number(interrupts_ticks());
            print("\nIRQ1 keyboard interrupts: ");
            print_number(interrupts_keyboard_count());
            print(interrupts_keyboard_active() ? "\nKeyboard input: interrupt driven\n"
                                               : "\nKeyboard input: polling\n");
        } else if (equal(line, "uptime")) {
            print("Uptime: ");
            print_number(interrupts_ticks() / TIMER_HZ);
            print(" seconds\n");
        } else if (equal(line, "mem")) {
            memory_print_stats();
        } else if (equal(line, "memmap")) {
            memory_print_map();
        } else if (equal(line, "memtest")) {
            memory_selftest();
        } else if (equal(line, "tasks")) {
            task_list();
        } else if (equal(line, "spawn")) {
            task_spawn_demo();
        } else if (equal(line, "tasktest")) {
            task_selftest();
        } else if (equal(line, "run")) {
            user_run("/hello.elf");
        } else if (starts_with(line, "run ")) {
            char *path = line + 4;
            while (*path == ' ')
                path++;
            user_run(path);
        } else if (starts_with(line, "./") || starts_with(line, "../") || *line == '/') {
            user_run(line);
        } else if (equal(line, "usertest")) {
            user_selftest();
        } else if (equal(line, "proctest")) {
            process_selftest();
        } else if (equal(line, "break")) {
            __asm__ volatile ("int3");
            print("Breakpoint returned.\n");
        } else if (equal(line, "fault divide")) {
            __asm__ volatile ("xor %%edx, %%edx; mov $1, %%eax; divl %%edx"
                              : : : "rax", "rdx", "cc");
        } else if (equal(line, "fault ud")) {
            __asm__ volatile ("ud2");
        } else if (equal(line, "fault page")) {
            __asm__ volatile ("movb $0, (%0)" : : "r"(VMM_FAULT_ADDRESS) : "memory");
        } else if (equal(line, "reboot")) {
            for (u32 i = 0; i < 100000; i++) {
                if (!(inb(0x64) & 2)) {
                    outb(0x64, 0xfe);
                    break;
                }
            }
        } else if (equal(line, "shutdown")) {
            outw(0x604, 0x2000);
            print("Power-off unavailable. System halted.\n");
            for (;;)
                __asm__ volatile ("cli; hlt");
        } else if (*line && disk_try_lock()) {
            if (!fs_command(line))
                print("Unknown command. Try 'help'.\n");
            disk_unlock();
        }
    }
    */
}
