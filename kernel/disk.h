#ifndef XURA_DISK_H
#define XURA_DISK_H
#include "types.h"

int disk_try_lock(void);
void disk_unlock(void);
u32 ata_identify(void);
int ata_read(u32 lba, u8 *data);
int ata_write(u32 lba, const u8 *data);
int write_verified(u32 lba, const u8 *source);
int same_bytes(const u8 *data, const u8 *expected, unsigned size);
int blank_sector(const u8 *data);
u32 disk_crc(const u8 *data, unsigned size);
int kernel_storage_command(char *line);
#endif
