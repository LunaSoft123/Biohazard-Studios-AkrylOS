#include "sata.h"
#include "../Akrylkernel/systable.h"

#define PCI_CONFIG_ADDR   0xCF8
#define PCI_CONFIG_DATA   0xCFC
#define AHCI_OPT_DMA_BASE 0x00130000
#define ATAPI_SECTOR_SIZE 2048

typedef struct {
    uint8_t   is_sata;
    uint16_t  io_base;
    uint16_t  ctrl_base;
    uint8_t   slave;
    HBA_PORT* ahci_port;
} OpticalDrive;

static OpticalDrive opt_drives[6];
static int opt_count = 0;

static inline uint8_t inb(uint16_t p) { uint8_t r; __asm__ __volatile__("inb %1, %0" : "=a"(r) : "Nd"(p)); return r; }
static inline void outb(uint16_t p, uint8_t v) { __asm__ __volatile__("outb %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint16_t inw(uint16_t p) { uint16_t r; __asm__ __volatile__("inw %1, %0" : "=a"(r) : "Nd"(p)); return r; }
static inline void outw(uint16_t p, uint16_t v) { __asm__ __volatile__("outw %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint32_t inl(uint16_t p) { uint32_t r; __asm__ __volatile__("inl %1, %0" : "=a"(r) : "Nd"(p)); return r; }
static inline void outl(uint16_t p, uint32_t v) { __asm__ __volatile__("outl %0, %1" : : "a"(v), "Nd"(p)); }

static void mem_zero(void* ptr, uint32_t size) {
    uint8_t* p = (uint8_t*)ptr;
    for (uint32_t i = 0; i < size; i++) p[i] = 0;
}

static void io_delay(uint16_t ctrl) {
    inb(ctrl); inb(ctrl); inb(ctrl); inb(ctrl);
}

static void scan_ide_cdrom(uint16_t io, uint16_t ctrl, uint8_t slave) {
    if (opt_count >= 6) return;
    outb(io + 6, slave ? 0xB0 : 0xA0);
    io_delay(ctrl);

    uint8_t st = inb(io + 7);
    if (st == 0xFF || st == 0x00) return;

    outb(io + 2, 0); outb(io + 3, 0); outb(io + 4, 0); outb(io + 5, 0);
    outb(io + 7, 0xA1); // IDENTIFY PACKET DEVICE
    io_delay(ctrl);

    st = inb(io + 7);
    if (st == 0x00 || st == 0xFF) return;

    uint32_t t = 100000;
    while ((st & 0x80) && t--) st = inb(io + 7);
    if (t == 0 || inb(io + 4) != 0x14 || inb(io + 5) != 0xEB) return;

    for (int i = 0; i < 256; i++) inw(io);

    opt_drives[opt_count].is_sata   = 0;
    opt_drives[opt_count].io_base   = io;
    opt_drives[opt_count].ctrl_base = ctrl;
    opt_drives[opt_count].slave     = slave;
    opt_count++;
}

static int read_ide_2048(OpticalDrive* d, uint32_t lba, uint8_t* buf) {
    outb(d->io_base + 6, d->slave ? 0xB0 : 0xA0);
    io_delay(d->ctrl_base);

    outb(d->io_base + 1, 0);
    outb(d->io_base + 4, 0x00);
    outb(d->io_base + 5, 0x08);
    outb(d->io_base + 7, ATA_CMD_PACKET);
    io_delay(d->ctrl_base);

    uint32_t t = 200000;
    uint8_t st = inb(d->io_base + 7);
    while ((st & 0x80) && t--) st = inb(d->io_base + 7);
    if (t == 0 || (st & 0x01)) return 0;

    uint8_t pkt[12] = { ATAPI_CMD_READ_12, 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba, 0, 0, 0, 1, 0, 0 };
    uint16_t* w = (uint16_t*)pkt;
    for (int i = 0; i < 6; i++) outw(d->io_base, w[i]);

    t = 500000;
    while (t--) {
        st = inb(d->io_base + 7);
        if (st & 0x01) return 0;
        if (!(st & 0x80) && (st & 0x08)) break;
    }
    if (t == 0) return 0;

    uint16_t* dst = (uint16_t*)buf;
    for (int i = 0; i < 1024; i++) dst[i] = inw(d->io_base);
    return 1;
}

static void scan_sata_cdrom(void) {
    uint8_t ahci_slot = 0;
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11);
            outl(PCI_CONFIG_ADDR, addr);
            if ((inl(PCI_CONFIG_DATA) & 0xFFFF) == 0xFFFF) continue;

            outl(PCI_CONFIG_ADDR, addr | 0x08);
            uint32_t cls = inl(PCI_CONFIG_DATA);
            if (((cls >> 24) & 0xFF) != 0x01 || ((cls >> 16) & 0xFF) != 0x06) continue;

            outl(PCI_CONFIG_ADDR, addr | 0x24);
            HBA_MEM* abar = (HBA_MEM*)(inl(PCI_CONFIG_DATA) & 0xFFFFFFF0);
            if (!abar) continue;

            abar->ghc |= (1U << 31);
            for (int p = 0; p < 32 && opt_count < 6 && ahci_slot < 4; p++) {
                if (!(abar->pi & (1U << p))) continue;
                uint32_t ssts = abar->ports[p].ssts;
                if ((ssts & 0x0F) != HBA_PORT_DET_PRESENT || ((ssts >> 8) & 0x0F) != HBA_PORT_IPM_ACTIVE) continue;
                if (abar->ports[p].sig != SATA_SIG_ATAPI) continue;

                HBA_PORT* port = &abar->ports[p];
                port->cmd &= ~(HBA_PxCMD_ST | HBA_PxCMD_FRE);
                uint32_t base = AHCI_OPT_DMA_BASE + (uint32_t)ahci_slot * 0x2000;
                mem_zero((void*)base, 0x2000);
                port->clb = base; port->clbu = 0;
                port->fb  = base + 0x400; port->fbu = 0;

                HBA_CMD_HEADER* hdr = (HBA_CMD_HEADER*)base;
                for (int i = 0; i < 32; i++) { hdr[i].prdtl = 1; hdr[i].ctba = base + 0x800 + i * 0x100; }
                port->serr = 0xFFFFFFFF; port->is = 0xFFFFFFFF;
                port->cmd |= HBA_PxCMD_FRE | HBA_PxCMD_ST;

                opt_drives[opt_count].is_sata   = 1;
                opt_drives[opt_count].ahci_port = port;
                opt_count++; ahci_slot++;
            }
        }
    }
}

static int read_sata_2048(OpticalDrive* d, uint32_t lba, uint8_t* buf) {
    HBA_PORT* port = d->ahci_port;
    port->is = 0xFFFFFFFF;

    uint8_t* dma = (uint8_t*)(AHCI_OPT_DMA_BASE + 0x8000);
    mem_zero(dma, ATAPI_SECTOR_SIZE);

    HBA_CMD_HEADER* hdr = (HBA_CMD_HEADER*)port->clb;
    hdr[0].cfl = sizeof(FIS_REG_H2D) / 4; hdr[0].a = 1; hdr[0].w = 0; hdr[0].prdtl = 1;

    HBA_CMD_TBL* tbl = (HBA_CMD_TBL*)hdr[0].ctba;
    mem_zero(tbl, sizeof(HBA_CMD_TBL));
    tbl->prdt_entry[0].dba = (uint32_t)dma;
    tbl->prdt_entry[0].dbc = ATAPI_SECTOR_SIZE - 1;

    tbl->acmd[0] = ATAPI_CMD_READ_12;
    tbl->acmd[2] = (uint8_t)(lba >> 24); tbl->acmd[3] = (uint8_t)(lba >> 16);
    tbl->acmd[4] = (uint8_t)(lba >> 8);  tbl->acmd[5] = (uint8_t)lba;
    tbl->acmd[9] = 1;

    FIS_REG_H2D* fis = (FIS_REG_H2D*)tbl->cfis;
    fis->fis_type = FIS_TYPE_REG_H2D; fis->c = 1; fis->command = ATA_CMD_PACKET;
    fis->lba1 = 0x00; fis->lba2 = 0x08;

    port->ci = 1;
    uint32_t t = 1000000;
    while (t-- && (port->ci & 1) && !(port->is & (1U << 30))) __asm__ __volatile__("pause");
    if (t == 0 || (port->is & (1U << 30))) return 0;

    for (int i = 0; i < ATAPI_SECTOR_SIZE; i++) buf[i] = dma[i];
    return 1;
}

int optidisc_read2048(uint8_t idx, uint32_t lba, uint8_t* buf) {
    if (idx >= opt_count || !buf) return 0;
    return opt_drives[idx].is_sata ? read_sata_2048(&opt_drives[idx], lba, buf)
                                   : read_ide_2048(&opt_drives[idx], lba, buf);
}

int optidisc_get_count(void) { return opt_count; }

int driver_main(void) {
    opt_count = 0;
    scan_ide_cdrom(0x1F0, 0x3F6, 0);
    scan_ide_cdrom(0x1F0, 0x3F6, 1);
    scan_ide_cdrom(0x170, 0x376, 0);
    scan_ide_cdrom(0x170, 0x376, 1);
    scan_sata_cdrom();
    return (opt_count > 0) ? 1 : 0;
}
