#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

typedef volatile struct {
    uint32_t clb;
    uint32_t clbu;
    uint32_t fb;
    uint32_t fbu;
    uint32_t is;
    uint32_t ie;
    uint32_t cmd;
    uint32_t rsv0;
    uint32_t tfd;
    uint32_t sig;
    uint32_t ssts;
    uint32_t sctl;
    uint32_t serr;
    uint32_t sact;
    uint32_t ci;
    uint32_t sntf;
    uint32_t fbs;
    uint32_t rsv1[11];
    uint32_t vendor[4];
} HBA_PORT;

typedef volatile struct {
    uint32_t cap;
    uint32_t ghc;
    uint32_t is;
    uint32_t pi;
    uint32_t vs;
    uint32_t ccc_ctl;
    uint32_t ccc_pts;
    uint32_t em_loc;
    uint32_t em_ctl;
    uint32_t cap2;
    uint32_t bohc;
    uint8_t  rsv[0xA0 - 0x2C];
    uint8_t  vendor[0x100 - 0xA0];
    HBA_PORT ports[32];
} HBA_MEM;

#pragma pack(push, 1)
typedef struct {
    uint8_t  cfl:5;
    uint8_t  a:1;
    uint8_t  w:1;
    uint8_t  p:1;
    uint8_t  r:1;
    uint8_t  b:1;
    uint8_t  c:1;
    uint8_t  rsv0:1;
    uint8_t  pmp:4;
    uint16_t prdtl;
    volatile uint32_t prdbc;
    uint32_t ctba;
    uint32_t ctbau;
    uint32_t rsv1[4];
} HBA_CMD_HEADER;

typedef struct {
    uint32_t dba;
    uint32_t dbau;
    uint32_t rsv0;
    uint32_t dbc:22;
    uint32_t rsv1:9;
    uint32_t i:1;
} HBA_PRDT_ENTRY;

typedef struct {
    uint8_t  cfis[64];
    uint8_t  acmd[16];
    uint8_t  rsv[48];
    HBA_PRDT_ENTRY prdt[1];
} HBA_CMD_TBL;

typedef struct {
    uint8_t  fis_type;
    uint8_t  pmport:4;
    uint8_t  rsv0:3;
    uint8_t  c:1;
    uint8_t  command;
    uint8_t  featurel;
    uint8_t  lba0;
    uint8_t  lba1;
    uint8_t  lba2;
    uint8_t  device;
    uint8_t  lba3;
    uint8_t  lba4;
    uint8_t  lba5;
    uint8_t  featureh;
    uint8_t  countl;
    uint8_t  counth;
    uint8_t  icc;
    uint8_t  control;
    uint8_t  rsv1[4];
} FIS_REG_H2D;
#pragma pack(pop)

#define HBA_PORT_CMD_ST  0x0001
#define HBA_PORT_CMD_SUD 0x0002
#define HBA_PORT_CMD_POD 0x0004
#define HBA_PORT_CMD_FRE 0x0010
#define HBA_PORT_CMD_FR  0x4000
#define HBA_PORT_CMD_CR  0x8000

static HBA_MEM*  abar = 0;
static HBA_PORT* active_port = 0;
static uint32_t  dma_phys_base = 0;

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
                    ((uint32_t)func << 8) | (off & 0xFC);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

static void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off, uint32_t val) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
                    ((uint32_t)func << 8) | (off & 0xFC);
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

static void port_stop_cmd(HBA_PORT* port) {
    port->cmd &= ~HBA_PORT_CMD_ST;
    port->cmd &= ~HBA_PORT_CMD_FRE;
    for (int i = 0; i < 1000000; i++) {
        if (!(port->cmd & HBA_PORT_CMD_FR) && !(port->cmd & HBA_PORT_CMD_CR)) break;
    }
}

static void port_start_cmd(HBA_PORT* port) {
    for (int i = 0; i < 1000000; i++) {
        if (!(port->cmd & HBA_PORT_CMD_CR)) break;
    }
    port->cmd |= HBA_PORT_CMD_FRE;
    port->cmd |= HBA_PORT_CMD_ST;
}

static int ahci_rw_sector(uint32_t lba, uint8_t* buf, int is_write) {
    if (!active_port || !dma_phys_base || !buf) return 0;

    active_port->is = (uint32_t)-1;

    HBA_CMD_HEADER* cmd_hdr = (HBA_CMD_HEADER*)(dma_phys_base + 0x0000);
    HBA_CMD_TBL*    cmd_tbl = (HBA_CMD_TBL*)(dma_phys_base + 0x0800);
    uint8_t*        sec_dma = (uint8_t*)(dma_phys_base + 0x1000);

    if (is_write) {
        for (int i = 0; i < 512; i++) sec_dma[i] = buf[i];
    }

    cmd_hdr->cfl   = sizeof(FIS_REG_H2D) / sizeof(uint32_t);
    cmd_hdr->w     = is_write ? 1 : 0;
    cmd_hdr->prdtl = 1;

    uint8_t* raw_tbl = (uint8_t*)cmd_tbl;
    for (uint32_t i = 0; i < sizeof(HBA_CMD_TBL); i++) raw_tbl[i] = 0;

    cmd_tbl->prdt[0].dba  = dma_phys_base + 0x1000;
    cmd_tbl->prdt[0].dbau = 0;
    cmd_tbl->prdt[0].dbc  = 511;
    cmd_tbl->prdt[0].i    = 1;

    FIS_REG_H2D* fis = (FIS_REG_H2D*)(&cmd_tbl->cfis);
    fis->fis_type = 0x27;
    fis->c        = 1;
    fis->command  = is_write ? 0x35 : 0x25;
    fis->device   = 1 << 6;

    fis->lba0 = (uint8_t)(lba & 0xFF);
    fis->lba1 = (uint8_t)((lba >> 8) & 0xFF);
    fis->lba2 = (uint8_t)((lba >> 16) & 0xFF);
    fis->lba3 = (uint8_t)((lba >> 24) & 0xFF);
    fis->countl = 1;

    for (int i = 0; i < 1000000; i++) {
        if (!(active_port->tfd & 0x88)) break;
    }

    active_port->ci = 1;

    for (int t = 0; t < 5000000; t++) {
        if (!(active_port->ci & 1)) {
            if (!is_write) {
                for (int i = 0; i < 512; i++) buf[i] = sec_dma[i];
            }
            return 1;
        }
        if (active_port->is & (1U << 30)) return 0;
    }
    return 0;
}

int drv_sata_read_sector(uint8_t drive, uint32_t lba, uint8_t* buf) {
    (void)drive;
    return ahci_rw_sector(lba, buf, 0);
}

int drv_sata_write_sector(uint8_t drive, uint32_t lba, const uint8_t* buf) {
    (void)drive;
    return ahci_rw_sector(lba, (uint8_t*)buf, 1);
}

int driver_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC) return 0;

    uint32_t abar_phys = 0;
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t id = pci_read32((uint8_t)bus, slot, func, 0x00);
                if ((id & 0xFFFF) == 0xFFFF) {
                    if (func == 0) break;
                    continue;
                }

                uint32_t class_reg = pci_read32((uint8_t)bus, slot, func, 0x08);
                uint8_t base_class = (class_reg >> 24) & 0xFF;
                uint8_t sub_class  = (class_reg >> 16) & 0xFF;

                if (base_class == 0x01 && sub_class == 0x06) {
                    uint32_t cmd = pci_read32((uint8_t)bus, slot, func, 0x04);
                    pci_write32((uint8_t)bus, slot, func, 0x04, cmd | 0x06);

                    abar_phys = pci_read32((uint8_t)bus, slot, func, 0x24) & 0xFFFFF000;
                    break;
                }
            }
            if (abar_phys) break;
        }
        if (abar_phys) break;
    }

    if (!abar_phys || !SYS_TABLE->vmm_map_mmio || !SYS_TABLE->pmm_alloc_frame) return 0;

    SYS_TABLE->vmm_map_mmio(abar_phys, 0x4000);
    abar = (HBA_MEM*)abar_phys;
    abar->ghc |= (1U << 31);

    if (abar->cap2 & 0x01) {
        abar->bohc |= 0x02;
        for (int i = 0; i < 1000000; i++) {
            if (!(abar->bohc & 0x01)) break;
        }
    }

    uint32_t pi = abar->pi;
    uint32_t max_ports = (abar->cap & 0x1F) + 1;
    if (max_ports > 32) max_ports = 32;

    for (uint32_t i = 0; i < max_ports; i++) {
        if (pi & (1U << i)) {
            HBA_PORT* p = &abar->ports[i];
            p->cmd |= (HBA_PORT_CMD_POD | HBA_PORT_CMD_SUD);
            p->serr = (uint32_t)-1;

            uint8_t det = p->ssts & 0x0F;
            if (det == 3 && p->sig == 0x00000101) {
                active_port = p;
                break;
            }
        }
    }

    if (!active_port) return 0;

    uint32_t p1 = SYS_TABLE->pmm_alloc_frame();
    uint32_t p2 = SYS_TABLE->pmm_alloc_frame();
    if (!p1 || !p2) return 0;
    dma_phys_base = p1;

    SYS_TABLE->vmm_map_mmio(dma_phys_base, 8192);

    uint8_t* dma_clear = (uint8_t*)dma_phys_base;
    for (int i = 0; i < 8192; i++) dma_clear[i] = 0;

    port_stop_cmd(active_port);
    active_port->clb  = dma_phys_base + 0x0000;
    active_port->clbu = 0;
    active_port->fb   = dma_phys_base + 0x0400;
    active_port->fbu  = 0;

    HBA_CMD_HEADER* cmd_hdr = (HBA_CMD_HEADER*)(dma_phys_base + 0x0000);
    cmd_hdr[0].ctba  = dma_phys_base + 0x0800;
    cmd_hdr[0].ctbau = 0;
    port_start_cmd(active_port);

    if (!SYS_TABLE->ata_read_sector) {
        SYS_TABLE->ata_read_sector  = drv_sata_read_sector;
        SYS_TABLE->ata_write_sector = drv_sata_write_sector;
    }

    return 1;
}
