#include "types.h"
#include "io.h"
#include "console.h"
#include "interrupts.h"
#include "memory.h"
#include "tasks.h"

#define KERNEL_SECTORS 64
#define PAYLOAD_SECTORS (KERNEL_SECTORS + 1)
#define NOTE_SECTOR PAYLOAD_SECTORS
#define MARKER_OFFSET 440
#define COM1 0x3f8
#define ATA_BASE 0x1f0
#define ATA_BUSY 0x80
#define ATA_READY_DATA 0x08
#define ATA_ERROR 0x21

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

static void putc(char c) {
    if (c == '\n') {
        serial_put('\r');
        serial_put('\n');
        column = 0;
        row++;
    } else if (c == '\b') {
        if (column) {
            column--;
        } else if (row) {
            row--;
            column = 79;
        }
        vga[row * 80 + column] = 0x0720;
        serial_put('\b');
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
        putc(*text++);
}

void print_number(u64 n) {
    char digits[20];
    unsigned count = 0;
    do {
        digits[count++] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    while (count)
        putc(digits[--count]);
}

void print_hex(u64 number) {
    static const char digits[] = "0123456789abcdef";
    print("0x");
    for (int shift = 60; shift >= 0; shift -= 4)
        putc(digits[(number >> shift) & 0xf]);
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

static char *shell_command(char *line) {
    while (*line == ' ')
        line++;
    /* Preserve the literal text supplied to echo and note. */
    if (!starts_with(line, "echo ") && !starts_with(line, "note ")) {
        char *end = line;
        while (*end)
            end++;
        while (end > line && end[-1] == ' ')
            *--end = 0;
    }
    return line;
}

static int get_key(void) {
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
    static u8 shifts, caps, extended, serial_cr;
    console_poll_input();
    if (serial_tail != serial_head) {
        u8 c = serial_input[serial_tail++];
        if (c == '\n' && serial_cr) {
            serial_cr = 0;
            return 0;
        }
        serial_cr = c == '\r';
        return c == '\r' ? '\n' : c == 127 ? '\b' : c;
    }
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
        extended = 1;
        return 0;
    }
    if (extended) {
        extended = 0;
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
    if (c >= 'a' && c <= 'z' && (!!shifts != caps))
        c = (char)(c - 'a' + 'A');
    else if (shifts && shifted[code])
        c = shifted[code];
    return c;
}

static void read_line(char *buffer, unsigned capacity) {
    unsigned length = 0;
    for (;;) {
        int c = get_key();
        if (c == '\n') {
            buffer[length] = 0;
            putc('\n');
            return;
        }
        if (c == '\b' && length) {
            length--;
            putc('\b');
        } else if (c >= 32 && c <= 126 && length + 1 < capacity) {
            buffer[length++] = (char)c;
            putc((char)c);
        }
        if (!c)
            task_sleep(1);
    }
}

static void ata_delay(void) {
    for (int i = 0; i < 4; i++)
        inb(0x3f6);
}

static int ata_wait(int need_data) {
    for (u32 attempt = 0; attempt < 1000000; attempt++) {
        u8 status = inb(ATA_BASE + 7);
        if (status == 0 || status == 0xff)
            return 0;
        if (status & ATA_BUSY)
            continue;
        if (status & ATA_ERROR)
            return 0;
        if (need_data ? (status & ATA_READY_DATA) : !(status & ATA_READY_DATA))
            return 1;
    }
    return 0;
}

static u32 ata_identify(void) {
    u16 words[256];
    outb(0x3f6, 2);
    outb(ATA_BASE + 6, 0xa0);
    ata_delay();
    outb(ATA_BASE + 2, 0);
    outb(ATA_BASE + 3, 0);
    outb(ATA_BASE + 4, 0);
    outb(ATA_BASE + 5, 0);
    outb(ATA_BASE + 7, 0xec);
    ata_delay();
    if (!ata_wait(1) || inb(ATA_BASE + 4) || inb(ATA_BASE + 5))
        return 0;
    for (unsigned i = 0; i < 256; i++)
        words[i] = inw(ATA_BASE);
    if (!(words[49] & (1 << 9)))
        return 0;
    if ((words[106] & 0xd000) == 0x5000 &&
        (((u32)words[118] << 16) | words[117]) != 256)
        return 0;
    return ((u32)words[61] << 16) | words[60];
}

static int ata_select(u32 lba) {
    if (lba >= (1u << 28))
        return 0;
    outb(ATA_BASE + 6, 0xe0 | (u8)(lba >> 24));
    ata_delay();
    if (!ata_wait(0))
        return 0;
    outb(ATA_BASE + 2, 1);
    outb(ATA_BASE + 3, (u8)lba);
    outb(ATA_BASE + 4, (u8)(lba >> 8));
    outb(ATA_BASE + 5, (u8)(lba >> 16));
    return 1;
}

static int ata_read(u32 lba, u8 *data) {
    if (!ata_select(lba))
        return 0;
    outb(ATA_BASE + 7, 0x20);
    ata_delay();
    if (!ata_wait(1))
        return 0;
    for (unsigned i = 0; i < 512; i += 2) {
        u16 word = inw(ATA_BASE);
        data[i] = (u8)word;
        data[i + 1] = (u8)(word >> 8);
    }
    return ata_wait(0);
}

static int ata_write(u32 lba, const u8 *data) {
    if (!ata_select(lba))
        return 0;
    outb(ATA_BASE + 7, 0x30);
    ata_delay();
    if (!ata_wait(1))
        return 0;
    for (unsigned i = 0; i < 512; i += 2)
        outw(ATA_BASE, (u16)data[i] | (u16)((u16)data[i + 1] << 8));
    ata_delay();
    if (!ata_wait(0))
        return 0;
    outb(ATA_BASE + 7, 0xe7);
    ata_delay();
    return ata_wait(0);
}

static int same_bytes(const u8 *data, const u8 *expected, unsigned size) {
    for (unsigned i = 0; i < size; i++) {
        if (data[i] != expected[i])
            return 0;
    }
    return 1;
}

static int blank_sector(const u8 *data) {
    for (unsigned i = 0; i < 512; i++) {
        if (data[i])
            return 0;
    }
    return 1;
}

static int write_verified(u32 lba, const u8 *source) {
    u8 sector[512];
    return ata_write(lba, source) && ata_read(lba, sector) &&
           same_bytes(sector, source, sizeof(sector));
}

/* The marker alone is insufficient: also check both boot stages against
   the current image or the published legacy layouts, before any writes. */
static int known_loader(const u8 *disk, const u8 *payload) {
    const unsigned size = 3 * 512;
    if (same_bytes(disk, payload, size))
        return 1;
    u32 crc = 0xffffffffu;
    for (unsigned i = 0; i < size; i++) {
        crc ^= disk[i];
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    crc = ~crc;
    return crc == 0xee12929au ||  /* 0.1.0, 32-bit */
           crc == 0x0e2887adu ||  /* 0.2.0, 64-bit */
           crc == 0x50fc90f1u;    /* 0.3.0 through 0.6.0 */
}

static void reinstall(const u8 *payload, u32 capacity) {
    u8 *backup = kmalloc(PAYLOAD_SECTORS * 512);
    if (!backup) {
        print("Insufficient memory for reinstall.\n");
        return;
    }
    for (u32 lba = 0; lba < PAYLOAD_SECTORS; lba++) {
        if (!ata_read(lba, backup + lba * 512)) {
            print("Cannot read target disk.\n");
            goto done;
        }
    }
    if (!known_loader(backup, payload)) {
        print("Unrecognized XuraOS boot layout. Reinstallation refused.\n");
        goto done;
    }
    print("XuraOS detected on primary IDE disk, ");
    print_number(capacity / 2048);
    print(" MiB.\n");
    print("Replace sectors 0-64 with this ISO. Keep the note at sector 65.\n");
    print("Type REINSTALL to continue: ");
    char answer[16];
    read_line(answer, sizeof(answer));
    if (!equal(answer, "REINSTALL")) {
        print("Reinstallation cancelled.\n");
        goto done;
    }
    /* Write the boot sector last. Restore attempted sectors on I/O errors
       while the original image is still available in RAM. */
    for (u32 step = 1; step <= PAYLOAD_SECTORS; step++) {
        u32 lba = step % PAYLOAD_SECTORS;
        if (write_verified(lba, payload + lba * 512))
            continue;
        int restored = 1;
        for (u32 previous = 1; previous <= step; previous++) {
            u32 target = previous % PAYLOAD_SECTORS;
            if (!write_verified(target, backup + target * 512))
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

static void install(void) {
    const u8 *payload = (const u8 *)0x20000;
    u8 sector[512];
    char answer[16];
    if (boot_drive >= 0x80) {
        print("Already running from a hard disk.\n");
        return;
    }
    u32 capacity = ata_identify();
    if (capacity <= NOTE_SECTOR) {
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
    for (u32 lba = 1; lba <= NOTE_SECTOR; lba++) {
        if (!ata_read(lba, sector)) {
            print("Cannot read target disk.\n");
            return;
        }
        if (!blank_sector(sector) &&
            (lba == NOTE_SECTOR || !same_bytes(sector, payload + lba * 512, 512))) {
            print("Target install area contains data. Installation refused.\n");
            return;
        }
    }
    print("Install to primary IDE disk, ");
    print_number(capacity / 2048);
    print(" MiB. This writes the first 66 sectors.\n");
    print("Type YES to continue: ");
    read_line(answer, sizeof(answer));
    if (!equal(answer, "YES")) {
        print("Installation cancelled.\n");
        return;
    }
    for (u32 lba = 1; lba < PAYLOAD_SECTORS; lba++) {
        const u8 *source = payload + lba * 512;
        if (!write_verified(lba, source)) {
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
                putc((char)sector[i]);
        }
        putc('\n');
    } else {
        print("Note read failed.\n");
    }
}

static void help(void) {
    print("help            List commands\n");
    print("version         Show system version\n");
    print("clear           Clear the console\n");
    print("echo <text>     Print text\n");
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
    print("run             Run the built-in Ring 3 program\n");
    print("usertest        Test user isolation and system calls\n");
    print("break           Test a recoverable breakpoint exception\n");
    print("fault <kind>    Test a fatal exception (divide, ud, page)\n");
    print("reboot          Restart the PC\n");
    print("shutdown        Power off a QEMU PC\n");
}

void kernel_main(u32 drive) {
    char input[256];
    boot_drive = drive;
    serial_init();
    clear();
    interrupts_init();
    print("XuraOS 0.6.1 | x86-64\n");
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
    print("Type 'help' for commands.\n\n");
    for (;;) {
        print("xura> ");
        read_line(input, sizeof(input));
        char *line = shell_command(input);
        if (equal(line, "help"))
            help();
        else if (equal(line, "version"))
            print("XuraOS 0.6.1 (x86-64 long mode)\n");
        else if (equal(line, "clear"))
            clear();
        else if (starts_with(line, "echo ")) {
            print(line + 5);
            putc('\n');
        }
        else if (equal(line, "disk")) {
            u32 capacity = ata_identify();
            if (capacity) {
                print("Primary IDE disk: ");
                print_number(capacity / 2048);
                print(" MiB\n");
            } else
                print("No primary IDE disk.\n");
        } else if (equal(line, "install"))
            install();
        else if (equal(line, "note"))
            note(0);
        else if (starts_with(line, "note "))
            note(line + 5);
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
            user_run();
        } else if (equal(line, "usertest")) {
            user_selftest();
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
        } else if (*line)
            print("Unknown command. Try 'help'.\n");
    }
}
