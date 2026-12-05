#ifndef DRIVER_FAT32_H
#define DRIVER_FAT32_H

#include <stdint.h>

void     fs_init(uint32_t drive_num, uint32_t fat_start, uint32_t data_start);
uint32_t fs_load_exec(const char* path, uint32_t load_addr);
char     fs_get_current_drive(void);
int      fs_set_current_drive(char letter);

#endif
