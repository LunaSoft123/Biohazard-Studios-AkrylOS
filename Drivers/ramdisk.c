#include <stdint.h>
#include "../Akrylkernel/systable.h"

// Virtual disk in RAM above 1 MB: address 0x00200000, size 1 MB (2048 sectors of 512 bytes)
#define RAMDISK_BASE_ADDR   0x00200000
#define RAMDISK_SIZE_BYTES  (1024 * 1024)
#define RAMDISK_SECTOR_SIZE 512
#define RAMDISK_TOTAL_SECS  (RAMDISK_SIZE_BYTES / RAMDISK_SECTOR_SIZE)

static uint8_t* ramdisk_mem = 0;
static int ramdisk_ready = 0;

static void mem_zero(void* dst, uint32_t size) {
    uint8_t* p = (uint8_t*)dst;
    for (uint32_t i = 0; i < size; i++) p[i] = 0;
}

static void mem_copy(void* dst, const void* src, uint32_t size) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < size; i++) d[i] = s[i];
}

// Formats the virtual disk into a minimal FAT32 volume in RAM
void ramdisk_format_fat32(void) {
    if (!ramdisk_mem) return;
    mem_zero(ramdisk_mem, RAMDISK_SIZE_BYTES);

    // FAT32 boot sector (sector 0)
    uint8_t* bs = ramdisk_mem;
    bs[0] = 0xEB; bs[1] = 0x58; bs[2] = 0x90;
    const char* oem = "AKRYLOS ";
    for (int i = 0; i < 8; i++) bs[3 + i] = (uint8_t)oem[i];

    *(uint16_t*)(bs + 11) = 512;                // Bytes per sector
    bs[13] = 1;                                 // Sectors per cluster
    *(uint16_t*)(bs + 14) = 32;                 // Reserved sectors
    bs[16] = 2;                                 // Number of FAT tables
    bs[21] = 0xF8;                              // Media type (HDD)
    *(uint32_t*)(bs + 32) = RAMDISK_TOTAL_SECS; // Total sectors (2048)
    *(uint32_t*)(bs + 36) = 16;                 // Size of one FAT in sectors
    *(uint32_t*)(bs + 44) = 2;                  // Root cluster = 2
    *(uint16_t*)(bs + 48) = 1;                  // FSInfo sector = 1
    bs[66] = 0x29;
    *(uint32_t*)(bs + 67) = 0x20261206; // Volume serial number
    const char* lbl = "RAMDISK    FAT32   ";
    for (int i = 0; i < 19; i++) bs[71 + i] = (uint8_t)lbl[i];
    bs[510] = 0x55;
    bs[511] = 0xAA;

    // Initialization of the first entries of the FAT table (sector 32)
    uint32_t* fat = (uint32_t*)(ramdisk_mem + 32 * 512);
    fat[0] = 0x0FFFFFF8;
    fat[1] = 0x0FFFFFFF;
    fat[2] = 0x0FFFFFFF; // End of root directory chain
}

int ramdisk_read_sector(uint8_t drive, uint32_t lba, uint8_t* buffer) {
    (void)drive;
    if (!ramdisk_ready || !buffer || lba >= RAMDISK_TOTAL_SECS) return 0;

    mem_copy(buffer, ramdisk_mem + lba * RAMDISK_SECTOR_SIZE, RAMDISK_SECTOR_SIZE);
    return 1;
}

int ramdisk_write_sector(uint8_t drive, uint32_t lba, const uint8_t* buffer) {
    (void)drive;
    if (!ramdisk_ready || !buffer || lba >= RAMDISK_TOTAL_SECS) return 0;

    mem_copy(ramdisk_mem + lba * RAMDISK_SECTOR_SIZE, buffer, RAMDISK_SECTOR_SIZE);
    return 1;
}

uint32_t ramdisk_get_sector_count(void) {
    return ramdisk_ready ? RAMDISK_TOTAL_SECS : 0;
}

int driver_main(void) {
    ramdisk_mem = (uint8_t*)RAMDISK_BASE_ADDR;
    ramdisk_format_fat32();
    ramdisk_ready = 1;
    return 1;
}
