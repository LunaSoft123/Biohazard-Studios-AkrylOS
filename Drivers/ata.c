#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

#define ATA_REG_DATA       0x00
#define ATA_REG_ERROR      0x01
#define ATA_REG_SECCOUNT   0x02
#define ATA_REG_LBA_LO     0x03
#define ATA_REG_LBA_MID    0x04
#define ATA_REG_LBA_HI     0x05
#define ATA_REG_DRIVE      0x06
#define ATA_REG_STATUS     0x07
#define ATA_REG_COMMAND    0x07

#define ATA_CMD_READ_PIO   0x20
#define ATA_CMD_WRITE_PIO  0x30
#define ATA_CMD_CACHE_FLUSH 0xE7
#define ATA_CMD_IDENTIFY   0xEC

#define ATA_SR_BSY         0x80
#define ATA_SR_DRDY        0x40
#define ATA_SR_ERR         0x01
#define ATA_SR_DRQ         0x08

typedef struct {
    uint8_t  present;
    uint16_t io_base;
    uint16_t ctrl_base;
    uint8_t  slave;
    uint32_t sectors;
} AtaDevice;

static AtaDevice ata_devs[4];
static int ata_dev_count = 0;

static void ata_io_wait(uint16_t ctrl) {
    inb(ctrl); inb(ctrl); inb(ctrl); inb(ctrl);
}

static int ata_wait_bsy(uint16_t io) {
    for (uint32_t i = 0; i < 1000000; i++) {
        uint8_t st = inb(io + ATA_REG_STATUS);
        if (st == 0xFF) return 0;
        if (!(st & ATA_SR_BSY)) return 1;
    }
    return 0;
}

static int ata_wait_drq(uint16_t io) {
    for (uint32_t i = 0; i < 1000000; i++) {
        uint8_t st = inb(io + ATA_REG_STATUS);
        if (st & ATA_SR_ERR) return 0;
        if (!(st & ATA_SR_BSY) && (st & ATA_SR_DRQ)) return 1;
    }
    return 0;
}

static int ata_probe_channel(uint16_t io, uint16_t ctrl, uint8_t slave) {
    // disable interrupts on the controller (nIEN = 2), since we work through PIO
    outb(ctrl, 0x02);

    outb(io + ATA_REG_DRIVE, slave ? 0xB0 : 0xA0);
    ata_io_wait(ctrl);

    outb(io + ATA_REG_SECCOUNT, 0);
    outb(io + ATA_REG_LBA_LO,   0);
    outb(io + ATA_REG_LBA_MID,  0);
    outb(io + ATA_REG_LBA_HI,   0);
    outb(io + ATA_REG_COMMAND,  ATA_CMD_IDENTIFY);
    ata_io_wait(ctrl);

    uint8_t status = inb(io + ATA_REG_STATUS);
    if (status == 0 || status == 0xFF) return 0; // Шина пуста

    if (!ata_wait_bsy(io)) return 0;

    // Check if it is ATAPI (CD-ROM)
    if (inb(io + ATA_REG_LBA_MID) != 0 || inb(io + ATA_REG_LBA_HI) != 0) return 0;

    if (!ata_wait_drq(io)) return 0;

    uint16_t id_buf[256];
    for (int i = 0; i < 256; i++) {
        id_buf[i] = inw(io + ATA_REG_DATA);
    }

    uint32_t total_sectors = ((uint32_t)id_buf[61] << 16) | id_buf[60];
    if (total_sectors == 0) total_sectors = 0x100000;

    if (ata_dev_count < 4) {
        ata_devs[ata_dev_count].present   = 1;
        ata_devs[ata_dev_count].io_base   = io;
        ata_devs[ata_dev_count].ctrl_base = ctrl;
        ata_devs[ata_dev_count].slave     = slave;
        ata_devs[ata_dev_count].sectors   = total_sectors;
        ata_dev_count++;
    }
    return 1;
}

int drv_ata_read_sector(uint8_t drive, uint32_t lba, uint8_t* buf) {
    if (drive >= ata_dev_count || !ata_devs[drive].present || !buf) return 0;

    AtaDevice* dev = &ata_devs[drive];
    uint16_t io = dev->io_base;

    if (!ata_wait_bsy(io)) return 0;

    outb(io + ATA_REG_DRIVE, (dev->slave ? 0xF0 : 0xE0) | ((lba >> 24) & 0x0F));
    ata_io_wait(dev->ctrl_base);

    outb(io + ATA_REG_SECCOUNT, 1);
    outb(io + ATA_REG_LBA_LO,   (uint8_t)(lba & 0xFF));
    outb(io + ATA_REG_LBA_MID,  (uint8_t)((lba >> 8) & 0xFF));
    outb(io + ATA_REG_LBA_HI,   (uint8_t)((lba >> 16) & 0xFF));
    outb(io + ATA_REG_COMMAND,  ATA_CMD_READ_PIO);

    if (!ata_wait_drq(io)) return 0;

    uint16_t* wbuf = (uint16_t*)buf;
    for (int i = 0; i < 256; i++) {
        wbuf[i] = inw(io + ATA_REG_DATA);
    }
    return 1;
}

int drv_ata_write_sector(uint8_t drive, uint32_t lba, const uint8_t* buf) {
    if (drive >= ata_dev_count || !ata_devs[drive].present || !buf) return 0;

    AtaDevice* dev = &ata_devs[drive];
    uint16_t io = dev->io_base;

    if (!ata_wait_bsy(io)) return 0;

    outb(io + ATA_REG_DRIVE, (dev->slave ? 0xF0 : 0xE0) | ((lba >> 24) & 0x0F));
    ata_io_wait(dev->ctrl_base);

    outb(io + ATA_REG_SECCOUNT, 1);
    outb(io + ATA_REG_LBA_LO,   (uint8_t)(lba & 0xFF));
    outb(io + ATA_REG_LBA_MID,  (uint8_t)((lba >> 8) & 0xFF));
    outb(io + ATA_REG_LBA_HI,   (uint8_t)((lba >> 16) & 0xFF));
    outb(io + ATA_REG_COMMAND,  ATA_CMD_WRITE_PIO);

    if (!ata_wait_drq(io)) return 0;

    const uint16_t* wbuf = (const uint16_t*)buf;
    for (int i = 0; i < 256; i++) {
        outw(io + ATA_REG_DATA, wbuf[i]);
    }

    outb(io + ATA_REG_COMMAND, ATA_CMD_CACHE_FLUSH);
    ata_wait_bsy(io);
    return 1;
}

int driver_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC) return 0;

    ata_dev_count = 0;
    for (int i = 0; i < 4; i++) ata_devs[i].present = 0;

    // Scan all 4 standard IDE channels
    ata_probe_channel(0x1F0, 0x3F6, 0); // Primary Master
    ata_probe_channel(0x1F0, 0x3F6, 1); // Primary Slave
    ata_probe_channel(0x170, 0x376, 0); // Secondary Master
    ata_probe_channel(0x170, 0x376, 1); // Secondary Slave

    if (ata_dev_count == 0) return 0;

    SYS_TABLE->ata_read_sector  = drv_ata_read_sector;
    SYS_TABLE->ata_write_sector = drv_ata_write_sector;
    return 1;
}
