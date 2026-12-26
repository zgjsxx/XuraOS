#include "disk.h"
#include "io.h"
#include "interrupts.h"

/* A user spawn can interrupt a shell filesystem operation. Never spin on
   a lock held by the interrupted task on this single-core system. */
static int disk_busy;

int disk_try_lock(void) {
    u64 flags = irq_save();
    int acquired = !disk_busy;
    disk_busy = 1;
    irq_restore(flags);
    return acquired;
}

void disk_unlock(void) {
    u64 flags = irq_save();
    disk_busy = 0;
    irq_restore(flags);
}

#define ATA_BASE 0x1f0
#define ATA_BUSY 0x80
#define ATA_READY_DATA 0x08
#define ATA_ERROR 0x21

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

u32 ata_identify(void) {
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

int ata_read(u32 lba, u8 *data) {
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

int ata_write(u32 lba, const u8 *data) {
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

int same_bytes(const u8 *data, const u8 *expected, unsigned size) {
    for (unsigned i = 0; i < size; i++) {
        if (data[i] != expected[i])
            return 0;
    }
    return 1;
}

int blank_sector(const u8 *data) {
    for (unsigned i = 0; i < 512; i++) {
        if (data[i])
            return 0;
    }
    return 1;
}

int write_verified(u32 lba, const u8 *source) {
    u8 sector[512];
    return ata_write(lba, source) && ata_read(lba, sector) &&
           same_bytes(sector, source, sizeof(sector));
}

u32 disk_crc(const u8 *data, unsigned size) {
    u32 crc = 0xffffffffu;
    for (unsigned i = 0; i < size; i++) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}
