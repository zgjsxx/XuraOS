#ifndef XURA_FS_H
#define XURA_FS_H
#include "types.h"

#define FS_FILE_SIZE 4096
#define FS_END_LBA 498

void fs_mount(u32 drive);
int fs_command(char *line);
int fs_read(const char *path, u8 *buffer, int report);
void fs_prompt(void);
void fs_echo(char *text);
#endif
