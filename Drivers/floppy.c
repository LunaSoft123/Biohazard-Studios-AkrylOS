#include <stdint.h>
#include "../Akrylkernel/systable.h"

// FDC (Primary Floppy Controller)
#define FDC_DOR   0x3F2 // Digital Output Register
#define FDC_MSR   0x3F4 // Main Status Register
#define FDC_FIFO  0x3F5 // Data FIFO
#define FDC_CCR   0x3F7 // Configuration Control Register

// 82077AA commands
#define CMD_SPECIFY      0x03
#define CMD_WRITE_DATA   0x45 // MFM + Write
#define CMD_READ_DATA    0x66 // MFM + Skip Deleted + Read
#define CMD_RECALIBRATE  0x07
#define CMD_SENSE_INT    0x08
#define CMD_SEEK         0x0F
#define CMD_VERSION      0x10

// DMA buffer for FDC (strictly below 16 MB and does not cross the 64 KB boundary)
#define FDC_DMA_BUF      0x00084000

static uint8_t floppy_drives_mask = 0; // бит 0 = A:, бит 1 = B:
static uint8_t motor_on[2] = {0, 0};

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static void fdc_delay(uint32_t count) {
    for (volatile uint32_t i = 0; i < count; i++) {
        __asm__ __volatile__("pause");
    }
}

static int fdc_send_byte(uint8_t val) {
    uint32_t timeout = 500000;
    while (timeout--) {
        uint8_t msr = inb(FDC_MSR);
        if ((msr & 0xC0) == 0x80) { // RQM=1, DIO=0 (ready to receive a byte)
            outb(FDC_FIFO, val);
            return 1;
        }
        __asm__ __volatile__("pause");
    }
    return 0;
}

static int fdc_read_byte(uint8_t* out_val) {
    uint32_t timeout = 500000;
    while (timeout--) {
        uint8_t msr = inb(FDC_MSR);
        if ((msr & 0xC0) == 0xC0) { // RQM=1, DIO=1 (ready to send a byte)
            *out_val = inb(FDC_FIFO);
            return 1;
        }
        __asm__ __volatile__("pause");
    }
    return 0;
}

static void fdc_sense_interrupt(uint8_t* st0, uint8_t* cyl) {
    fdc_send_byte(CMD_SENSE_INT);
    uint8_t s = 0, c = 0;
    fdc_read_byte(&s);
    fdc_read_byte(&c);
    if (st0) *st0 = s;
    if (cyl) *cyl = c;
}

static void fdc_motor_control(uint8_t drive, int enable) {
    if (drive > 1) return;
    if (enable) {
        if (!motor_on[drive]) {
            uint8_t dor = (uint8_t)(0x0C | drive | (1U << (4 + drive)));
            outb(FDC_DOR, dor);
            motor_on[drive] = 1;
            fdc_delay(800000); // Spinning up the floppy disk spindle
        }
    } else {
        outb(FDC_DOR, 0x0C);
        motor_on[0] = 0;
        motor_on[1] = 0;
    }
}

static void fdc_setup_dma(int is_write) {
    uint32_t addr = FDC_DMA_BUF;
    uint16_t count = 511; // 512 байт (N - 1)

    outb(0x0A, 0x06); // Mask DMA channel 2 (2 | 4)
    outb(0x0C, 0xFF); // Reset low/high byte trigger
    outb(0x04, (uint8_t)(addr & 0xFF));
    outb(0x04, (uint8_t)((addr >> 8) & 0xFF));
    outb(0x81, (uint8_t)((addr >> 16) & 0xFF)); // Memory Page (Page Register for Channel 2)

    outb(0x0C, 0xFF);
    outb(0x05, (uint8_t)(count & 0xFF));
    outb(0x05, (uint8_t)((count >> 8) & 0xFF));

    // Channel 2 Mode: Single Transfer, Auto-init off, Increment
    // 0x46 = write from device to memory (Read sector), 0x4A = read from memory to device (Write sector)
    outb(0x0B, is_write ? 0x4A : 0x46);
    outb(0x0A, 0x02); // Размаскируем DMA канал 2
}

static int fdc_recalibrate(uint8_t drive) {
    fdc_motor_control(drive, 1);
    for (int retry = 0; retry < 3; retry++) {
        if (!fdc_send_byte(CMD_RECALIBRATE)) return 0;
        if (!fdc_send_byte(drive)) return 0;
        fdc_delay(400000);

        uint8_t st0 = 0, cyl = 0;
        fdc_sense_interrupt(&st0, &cyl);
        if ((st0 & 0x20) && cyl == 0) return 1;
    }
    return 0;
}

static int fdc_seek(uint8_t drive, uint8_t cyl, uint8_t head) {
    fdc_motor_control(drive, 1);
    for (int retry = 0; retry < 3; retry++) {
        if (!fdc_send_byte(CMD_SEEK)) return 0;
        if (!fdc_send_byte((uint8_t)((head << 2) | drive))) return 0;
        if (!fdc_send_byte(cyl)) return 0;
        fdc_delay(300000);

        uint8_t st0 = 0, cur_cyl = 0;
        fdc_sense_interrupt(&st0, &cur_cyl);
        if ((st0 & 0x20) && cur_cyl == cyl) return 1;
    }
    return 0;
}

static void fdc_reset(void) {
    outb(FDC_DOR, 0x00); // Reset the controller
    fdc_delay(100000);
    outb(FDC_DOR, 0x0C); // Enable FDC + DMA/IRQ
    fdc_delay(200000);

    for (int i = 0; i < 4; i++) {
        fdc_sense_interrupt(0, 0);
    }

    outb(FDC_CCR, 0x00); // Speed ​​500 Kbps (for 1.44 MB floppy disks)

    // SPECIFY command (Step Rate = 8ms, Head Unload = 240ms, Head Load = 16ms, NDMA = 0)
    fdc_send_byte(CMD_SPECIFY);
    fdc_send_byte(0xDF);
    fdc_send_byte(0x02);
}

static int floppy_rw_sector(uint8_t drive, uint32_t lba, uint8_t* buffer, int is_write) {
    if (drive > 1 || !(floppy_drives_mask & (1U << drive))) return 0;
    if (lba >= 2880) return 0; // Standard floppy disk 1.44 MB = 2880 sectors

    // Convert LBA to CHS (18 sectors per track, 2 heads)
    uint8_t cyl  = (uint8_t)(lba / 36);
    uint8_t temp = (uint8_t)(lba % 36);
    uint8_t head = (uint8_t)(temp / 18);
    uint8_t sect = (uint8_t)((temp % 18) + 1);

    uint8_t* dma_ptr = (uint8_t*)FDC_DMA_BUF;
    if (is_write) {
        for (int i = 0; i < 512; i++) dma_ptr[i] = buffer[i];
    }

    fdc_motor_control(drive, 1);

    for (int attempt = 0; attempt < 3; attempt++) {
        if (!fdc_seek(drive, cyl, head)) {
            fdc_recalibrate(drive);
            continue;
        }

        fdc_setup_dma(is_write);

        if (!fdc_send_byte(is_write ? CMD_WRITE_DATA : CMD_READ_DATA)) continue;
        if (!fdc_send_byte((uint8_t)((head << 2) | drive))) continue;
        if (!fdc_send_byte(cyl)) continue;
        if (!fdc_send_byte(head)) continue;
        if (!fdc_send_byte(sect)) continue;
        if (!fdc_send_byte(0x02)) continue; // Sector size: 2 = 512 bytes
        if (!fdc_send_byte(18)) continue;   // EOT
        if (!fdc_send_byte(0x1B)) continue; // GPL
        if (!fdc_send_byte(0xFF)) continue; // DTL

        fdc_delay(500000);

        uint8_t st0 = 0, st1 = 0, st2 = 0, r_cyl = 0, r_head = 0, r_sect = 0, r_size = 0;
        if (!fdc_read_byte(&st0)) continue;
        fdc_read_byte(&st1);
        fdc_read_byte(&st2);
        fdc_read_byte(&r_cyl);
        fdc_read_byte(&r_head);
        fdc_read_byte(&r_sect);
        fdc_read_byte(&r_size);

        // Check the termination code in ST0 (bits 7..6 == 00 means normal termination)
        if ((st0 & 0xC0) == 0x00) {
            if (!is_write) {
                for (int i = 0; i < 512; i++) buffer[i] = dma_ptr[i];
            }
            fdc_motor_control(drive, 0);
            return 1;
        }
    }

    fdc_motor_control(drive, 0);
    return 0;
}

int floppy_read_sector(uint8_t drive, uint32_t lba, uint8_t* buffer) {
    return floppy_rw_sector(drive, lba, buffer, 0);
}

int floppy_write_sector(uint8_t drive, uint32_t lba, const uint8_t* buffer) {
    return floppy_rw_sector(drive, lba, (uint8_t*)buffer, 1);
}

uint8_t floppy_get_drives_mask(void) {
    return floppy_drives_mask;
}

int driver_main(void) {
    floppy_drives_mask = 0;

    // Check CMOS register 0x10 (floppy drive types in BIOS)
    outb(0x70, 0x10);
    uint8_t cmos_fd = inb(0x71);
    if ((cmos_fd >> 4) != 0)   floppy_drives_mask |= 0x01; // Дисковод A:
    if ((cmos_fd & 0x0F) != 0) floppy_drives_mask |= 0x02; // Дисковод B:

    if (floppy_drives_mask == 0) return 0;

    // Check the physical response of the FDC controller
    uint8_t msr = inb(FDC_MSR);
    if (msr == 0xFF) {
        floppy_drives_mask = 0;
        return 0;
    }

    fdc_reset();

    if (!fdc_send_byte(CMD_VERSION)) {
        floppy_drives_mask = 0;
        return 0;
    }
    uint8_t ver = 0;
    if (!fdc_read_byte(&ver) || ver == 0xFF || ver == 0x00) {
        floppy_drives_mask = 0;
        return 0;
    }

    return 1;
}
