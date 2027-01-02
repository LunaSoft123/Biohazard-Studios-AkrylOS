#ifndef ATA_H
#define ATA_H

#include <stdint.h>

int ata_identify(uint8_t drive);
int ata_read_sector(uint8_t drive, uint32_t lba, uint8_t* buffer);
int ata_write_sector(uint8_t drive, uint32_t lba, const uint8_t* buffer);
int driver_main(void);

#endif
