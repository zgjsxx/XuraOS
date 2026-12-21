typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

_Static_assert(sizeof(void *) == 8, "XuraOS requires a 64-bit kernel");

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
static u8 serial_input[256];
static u8 serial_head, serial_tail;
static int serial_available;

static void outb(u16 port, u8 value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static u8 inb(u16 port) {
    u8 value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void outw(u16 port, u16 value) {
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static u16 inw(u16 port) {
    u16 value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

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

static void serial_poll(void) {
    if (!serial_available)
        return;
    while (inb(COM1 + 5) & 1) {
        u8 c = inb(COM1);
        u8 next = (u8)(serial_head + 1);
        if (next != serial_tail) {
            serial_input[serial_head] = c;
            serial_head = next;
        }
    }
}

static void serial_put(char c) {
    if (!serial_available)
        return;
    for (u32 i = 0; i < 100000; i++) {
        serial_poll();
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

static void print(const char *text) {
    while (*text)
        putc(*text++);
}

static void print_number(u32 n) {
    char digits[10];
    unsigned count = 0;
    do {
        digits[count++] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    while (count)
        putc(digits[--count]);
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
    serial_poll();
    if (serial_tail != serial_head) {
        u8 c = serial_input[serial_tail++];
        if (c == '\n' && serial_cr) {
            serial_cr = 0;
            return 0;
        }
        serial_cr = c == '\r';
        return c == '\r' ? '\n' : c == 127 ? '\b' : c;
    }
    if (!(inb(0x64) & 1))
        return 0;
    u8 code = inb(0x60);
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
        __asm__ volatile ("pause");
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
        print("XuraOS is already installed on this disk.\n");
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
        if (!ata_write(lba, source) || !ata_read(lba, sector) ||
            !same_bytes(sector, source, 512)) {
            print("Kernel write or verification failed. Disk is not bootable.\n");
            return;
        }
    }
    for (unsigned i = 0; i < 512; i++)
        sector[i] = 0;
    if (!ata_write(NOTE_SECTOR, sector) || !ata_write(0, payload) ||
        !ata_read(0, sector) || !same_bytes(sector, payload, 512)) {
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
    print("install         Install XuraOS to a blank IDE disk\n");
    print("note [text]     Read or save a persistent note\n");
    print("reboot          Restart the PC\n");
    print("shutdown        Power off a QEMU PC\n");
}

void kernel_main(u32 drive) {
    char line[256];
    boot_drive = drive;
    serial_init();
    clear();
    print("XuraOS 0.2.0 | x86-64\n");
    print(drive < 0x80 ? "Live ISO session\n" : "Installed disk session\n");
    print("Type 'help' for commands.\n\n");
    for (;;) {
        print("xura> ");
        read_line(line, sizeof(line));
        if (equal(line, "help"))
            help();
        else if (equal(line, "version"))
            print("XuraOS 0.2.0 (x86-64 long mode)\n");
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
        else if (equal(line, "reboot")) {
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
