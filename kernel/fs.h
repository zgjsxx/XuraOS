#ifndef XURA_FS_H
#define XURA_FS_H
#include "types.h"

#define FS_FILE_SIZE 8192
#define FS_END_LBA 738

void fs_mount(u32 drive);
int fs_command(char *line);
int fs_read_program(const char *path, u8 *buffer, int report);
int fs_read(const char *path, u8 *buffer, int report);
int fs_read_at(const char *path, u8 *buffer, unsigned offset, unsigned size);
int fs_file_id(const char *path);
int fs_read_id_at(unsigned id, u8 *buffer, unsigned offset, unsigned size);
int fs_write_id_at(unsigned id, const u8 *buffer, unsigned offset, unsigned size);
void fs_prompt(void);
void fs_echo(char *text);
#endif
