#include "hal.h"
#include "io.h"

static void ata_get_ports(uint8_t drive, uint16_t* io_base, uint16_t* ctrl_base) {
    if (drive < 2) {
        *io_base   = 0x1F0;
        *ctrl_base = 0x3F6;
    } else {
        *io_base   = 0x170;
        *ctrl_base = 0x376;
    }
}

static void ata_select_drive(uint16_t io_base, uint16_t ctrl_base, uint8_t drive, uint32_t lba) {
    uint8_t drive_bit = (drive & 1) ? 0x10 : 0x00;
    outb(io_base + 6, 0xE0 | drive_bit | ((lba >> 24) & 0x0F));
    for (int i = 0; i < 4; i++) inb(ctrl_base);
}

int hal_ata_identify(uint8_t drive) {
    if (drive >= 4) return 0;
    uint16_t io_base, ctrl_base;
    ata_get_ports(drive, &io_base, &ctrl_base);

    ata_select_drive(io_base, ctrl_base, drive, 0);

    outb(io_base + 2, 0);
    outb(io_base + 3, 0);
    outb(io_base + 4, 0);
    outb(io_base + 5, 0);
    outb(io_base + 7, 0xEC);

    uint8_t status = inb(io_base + 7);
    if (status == 0 || status == 0xFF) return 0;

    uint32_t timeout = 100000;
    while ((status & 0x80) && timeout--) {
        status = inb(io_base + 7);
    }
    if (timeout == 0) return 0;

    // Отсеиваем ATAPI (CD-ROM) и не-ATA устройства
    if (inb(io_base + 4) != 0 || inb(io_base + 5) != 0) {
        return 0;
    }

    timeout = 100000;
    while (!(status & 0x08) && !(status & 0x01) && timeout--) {
        status = inb(io_base + 7);
    }
    if (timeout == 0 || (status & 0x01)) return 0;

    for (int i = 0; i < 256; i++) {
        inw(io_base);
    }
    return 1;
}

int hal_ata_read_sector(uint8_t drive, uint32_t lba, uint8_t* buffer) {
    if (drive >= 4) return 0;
    uint16_t io_base, ctrl_base;
    ata_get_ports(drive, &io_base, &ctrl_base);

    ata_select_drive(io_base, ctrl_base, drive, lba);

    uint8_t status = inb(io_base + 7);
    if (status == 0xFF || status == 0x00) {
        return 0;
    }

    outb(io_base + 2, 1);
    outb(io_base + 3, (uint8_t)(lba & 0xFF));
    outb(io_base + 4, (uint8_t)((lba >> 8) & 0xFF));
    outb(io_base + 5, (uint8_t)((lba >> 16) & 0xFF));
    outb(io_base + 7, 0x20);

    uint32_t timeout = 100000;
    while (timeout--) {
        status = inb(io_base + 7);
        if (status & 0x01) return 0;
        if (!(status & 0x80) && (status & 0x08)) {
            break;
        }
    }
    if (timeout == 0) return 0;

    uint16_t* ptr = (uint16_t*)buffer;
    for (int i = 0; i < 256; i++) {
        ptr[i] = inw(io_base);
    }
    return 1;
}
