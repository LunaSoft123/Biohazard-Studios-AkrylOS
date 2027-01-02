#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

// ===========================================================================
// EHCI Controller Registers (Capability & Operational)
// ===========================================================================
typedef volatile struct {
    uint8_t  caplength;
    uint8_t  rsv;
    uint16_t hciversion;
    uint32_t hcsparams;
    uint32_t hccparams;
    uint64_t hcsp_portroute;
} EHCI_CAP_REGS;

typedef volatile struct {
    uint32_t usbcmd;
    uint32_t usbsts;
    uint32_t usbintr;
    uint32_t frindex;
    uint32_t ctrldssegment;
    uint32_t periodiclistbase;
    uint32_t asynclistaddr;
    uint32_t rsv[9];
    uint32_t configflag;
    uint32_t portsc[16];
} EHCI_OP_REGS;

#define EHCI_CMD_RUN        (1U << 0)
#define EHCI_CMD_RESET      (1U << 1)
#define EHCI_CMD_PSE        (1U << 4)
#define EHCI_CMD_ASE        (1U << 5)
#define EHCI_CMD_IAAD       (1U << 6)

#define EHCI_STS_IAA        (1U << 5)
#define EHCI_STS_HALTED     (1U << 12)
#define EHCI_STS_ASS        (1U << 15)

#define EHCI_PORT_CCS       (1U << 0)
#define EHCI_PORT_CSC       (1U << 1)
#define EHCI_PORT_PE        (1U << 2)
#define EHCI_PORT_PEC       (1U << 3)
#define EHCI_PORT_OCC       (1U << 5)
#define EHCI_PORT_RESET     (1U << 8)
#define EHCI_PORT_LS_MASK   (3U << 10)
#define EHCI_PORT_LS_K      (1U << 10)
#define EHCI_PORT_POWER     (1U << 12)
#define EHCI_PORT_OWNER     (1U << 13)

// ===========================================================================
// Hardware DMA structures (32-byte alignment)
// ===========================================================================
typedef struct __attribute__((aligned(32))) {
    uint32_t next_qtd;
    uint32_t alt_next_qtd;
    uint32_t token;
    uint32_t buffer[5];
    uint32_t ext_buffer[5];
} EHCI_QTD;

typedef struct __attribute__((aligned(32))) {
    uint32_t horiz_link;
    uint32_t ep_chars;
    uint32_t ep_caps;
    uint32_t cur_qtd;
    uint32_t next_qtd;
    uint32_t alt_next_qtd;
    uint32_t token;
    uint32_t buffer[5];
    uint32_t ext_buffer[5];
    uint32_t pad[3];
} EHCI_QH;

#pragma pack(push, 1)
typedef struct {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} USB_SETUP_PACKET;

typedef struct {
    uint32_t dCBWSignature;
    uint32_t dCBWTag;
    uint32_t dCBWDataTransferLength;
    uint8_t  bmCBWFlags;
    uint8_t  bCBWLUN;
    uint8_t  bCBWCBLength;
    uint8_t  CBWCB[16];
} USB_MSC_CBW;

typedef struct {
    uint32_t dCSWSignature;
    uint32_t dCSWTag;
    uint32_t dCSWDataResidue;
    uint8_t  bCSWStatus;
} USB_MSC_CSW;
#pragma pack(pop)

// ===========================================================================
// Driver state
// ===========================================================================
static EHCI_CAP_REGS* ehci_cap = 0;
static EHCI_OP_REGS*  ehci_op  = 0;
static uint32_t       dma_ctrl_phys = 0; // 4 KB for QH, qTD, Setup and descriptors
static uint32_t       dma_data_phys = 0; // 4 KB for the Bulk sector buffer (512..4096 B)

static uint8_t  usb_dev_addr  = 0;
static uint8_t  usb_iface_num = 0;
static uint8_t  usb_max_lun   = 0;
static uint8_t  ep_bulk_in    = 0;
static uint8_t  ep_bulk_out   = 0;
static uint16_t ep_in_mps     = 512;
static uint16_t ep_out_mps    = 512;
static uint8_t  toggle_in     = 0;
static uint8_t  toggle_out    = 0;
static uint32_t cbw_tag       = 1;
static uint32_t block_size    = 512;

// ===========================================================================
// PCI and Memory Helper Functions
// ===========================================================================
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

static void ehci_delay(uint32_t iters) {
    for (volatile uint32_t i = 0; i < iters; i++) {
        __asm__ __volatile__("pause");
    }
}

static void mem_zero(void* ptr, uint32_t len) {
    uint8_t* p = (uint8_t*)ptr;
    for (uint32_t i = 0; i < len; i++) p[i] = 0;
}

static void mem_copy(void* dst, const void* src, uint32_t len) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < len; i++) d[i] = s[i];
}

// ===========================================================================
// Managing Async Schedule EHCI
// ===========================================================================
static void ehci_async_enable(uint32_t qh_phys) {
    ehci_op->asynclistaddr = qh_phys;
    ehci_op->usbsts = 0x3F; // Reset old status flags (WC)
    ehci_op->usbcmd |= EHCI_CMD_ASE;
    for (int i = 0; i < 1000000; i++) {
        if (ehci_op->usbsts & EHCI_STS_ASS) break;
    }
}

static void ehci_async_disable(void) {
    ehci_op->usbcmd &= ~EHCI_CMD_ASE;
    for (int i = 0; i < 1000000; i++) {
        if (!(ehci_op->usbsts & EHCI_STS_ASS)) break;
    }
}

static int ehci_execute_qh(EHCI_QH* head_qh, EHCI_QH* work_qh, EHCI_QTD* last_qtd) {
    head_qh->horiz_link = ((uint32_t)work_qh) | 0x02;
    work_qh->horiz_link = ((uint32_t)head_qh) | 0x02;

    ehci_async_enable((uint32_t)head_qh);

    int success = 0;
    for (int timeout = 0; timeout < 2500000; timeout++) {
        uint32_t tok = last_qtd->token;
        if (!(tok & (1U << 7))) { // Бит Active сброшен
            if (!(tok & 0x7E)) {  // No Halted/DataBuffer/Babble/XactErr errors
                success = 1;
            }
            break;
        }
        __asm__ __volatile__("pause");
    }

    ehci_async_disable();
    head_qh->horiz_link = ((uint32_t)head_qh) | 0x02;
    return success;
}

// ===========================================================================
// USB Transactions (Control & Bulk)
// ===========================================================================
static int usb_control_transfer(uint8_t dev_addr, USB_SETUP_PACKET* setup, void* data, uint16_t len, int dir_in) {
    if (len > 1024) return 0;

    EHCI_QH*  head_qh   = (EHCI_QH*)(dma_ctrl_phys + 0x000);
    EHCI_QH*  work_qh   = (EHCI_QH*)(dma_ctrl_phys + 0x080);
    EHCI_QTD* qtd_setup = (EHCI_QTD*)(dma_ctrl_phys + 0x100);
    EHCI_QTD* qtd_data  = (EHCI_QTD*)(dma_ctrl_phys + 0x140);
    EHCI_QTD* qtd_stat  = (EHCI_QTD*)(dma_ctrl_phys + 0x180);
    uint8_t*  buf_setup = (uint8_t*)(dma_ctrl_phys + 0x200);
    uint8_t*  buf_data  = (uint8_t*)(dma_ctrl_phys + 0x400);

    mem_zero(head_qh, sizeof(EHCI_QH));
    mem_zero(work_qh, sizeof(EHCI_QH));
    mem_zero(qtd_setup, sizeof(EHCI_QTD));
    mem_zero(qtd_data, sizeof(EHCI_QTD));
    mem_zero(qtd_stat, sizeof(EHCI_QTD));

    head_qh->ep_chars = (1U << 15); // H-bit = 1
    head_qh->next_qtd = 1;
    head_qh->token    = (1U << 6);  // Halted

    mem_copy(buf_setup, setup, sizeof(USB_SETUP_PACKET));
    if (len > 0 && !dir_in && data) {
        mem_copy(buf_data, data, len);
    }

    // 1. SETUP stage
    qtd_setup->alt_next_qtd = 1;
    qtd_setup->token        = (8U << 16) | (3U << 10) | (2U << 8) | (1U << 7);
    qtd_setup->buffer[0] = (uint32_t)buf_setup;
    qtd_setup->buffer[1] = ((uint32_t)buf_setup & 0xFFFFF000) + 0x1000;
    // ...
    qtd_data->buffer[0]  = (uint32_t)buf_data;
    qtd_data->buffer[1]  = ((uint32_t)buf_data & 0xFFFFF000) + 0x1000;


    // 2. STATUS stage
    uint32_t stat_pid = dir_in ? 0U : 1U;
    qtd_stat->next_qtd     = 1;
    qtd_stat->alt_next_qtd = 1;
    qtd_stat->token        = (1U << 31) | (3U << 10) | (stat_pid << 8) | (1U << 7);

    // 3. DATA stage
    if (len > 0) {
        uint32_t data_pid = dir_in ? 1U : 0U;
        qtd_data->next_qtd     = (uint32_t)qtd_stat;
        qtd_data->alt_next_qtd = 1;
        qtd_data->token        = (1U << 31) | ((uint32_t)len << 16) | (3U << 10) | (data_pid << 8) | (1U << 7);
        qtd_data->buffer[0]    = (uint32_t)buf_data;
        qtd_setup->next_qtd    = (uint32_t)qtd_data;
    } else {
        qtd_setup->next_qtd    = (uint32_t)qtd_stat;
    }

    // Endpoint 0: High-Speed ​​(EPS = 2), MPS = 64, DTC = 1
    work_qh->ep_chars = (1U << 27) | (64U << 16) | (1U << 14) | (2U << 12) | (dev_addr & 0x7F);
    work_qh->ep_caps  = (1U << 30);
    work_qh->next_qtd = (uint32_t)qtd_setup;

    if (!ehci_execute_qh(head_qh, work_qh, qtd_stat)) return 0;

    if (len > 0 && dir_in && data) {
        mem_copy(data, buf_data, len);
    }
    return 1;
}

static int usb_clear_halt(uint8_t ep_addr) {
    USB_SETUP_PACKET pkt = { 0x02, 0x01, 0x0000, ep_addr, 0 }; // CLEAR_FEATURE(ENDPOINT_HALT)
    return usb_control_transfer(usb_dev_addr, &pkt, 0, 0, 0);
}

static int usb_bulk_transfer(uint8_t ep, uint16_t mps, uint8_t* toggle, void* buf, uint32_t len, int dir_in) {
    if (len > 4096) return 0;

    EHCI_QH*  head_qh  = (EHCI_QH*)(dma_ctrl_phys + 0x000);
    EHCI_QH*  work_qh  = (EHCI_QH*)(dma_ctrl_phys + 0x080);
    EHCI_QTD* qtd_bulk = (EHCI_QTD*)(dma_ctrl_phys + 0x1C0);
    uint8_t*  dma_buf  = (uint8_t*)dma_data_phys;

    mem_zero(head_qh, sizeof(EHCI_QH));
    mem_zero(work_qh, sizeof(EHCI_QH));
    mem_zero(qtd_bulk, sizeof(EHCI_QTD));

    head_qh->ep_chars = (1U << 15);
    head_qh->next_qtd = 1;
    head_qh->token    = (1U << 6);

    if (!dir_in && len > 0) {
        mem_copy(dma_buf, buf, len);
    }

    uint32_t pid = dir_in ? 1U : 0U;
    qtd_bulk->next_qtd     = 1;
    qtd_bulk->alt_next_qtd = 1;
    qtd_bulk->token        = ((uint32_t)(*toggle & 1) << 31) | (len << 16) | (3U << 10) | (pid << 8) | (1U << 7);
    qtd_bulk->buffer[0] = (uint32_t)dma_buf;
    qtd_bulk->buffer[1] = ((uint32_t)dma_buf & 0xFFFFF000) + 0x1000;

    work_qh->ep_chars = ((uint32_t)mps << 16) | (1U << 14) | (2U << 12) | ((uint32_t)(ep & 0x0F) << 8) | (usb_dev_addr & 0x7F);
    work_qh->ep_caps = (1U << 30);
    work_qh->next_qtd = (uint32_t)qtd_bulk;

if (!ehci_execute_qh(head_qh, work_qh, qtd_bulk)) {
    // If the endpoint is frozen (Halted / STALL), reset it
    if (qtd_bulk->token & (1U << 6)) {
        usb_clear_halt((uint8_t)(ep | (dir_in ? 0x80 : 0x00)));
        *toggle = 0;
    }
    return 0;
}

*toggle = (uint8_t)((qtd_bulk->token >> 31) & 1);
if (dir_in && len > 0) mem_copy(buf, dma_buf, len);
return 1;
}

// ===========================================================================
// USB Mass Storage Protocol (Bulk-Only Transport + SCSI)
// ===========================================================================
static void usb_msc_bot_reset(void) {
    USB_SETUP_PACKET rst = { 0x21, 0xFF, 0, usb_iface_num, 0 }; // Bulk-Only Mass Storage Reset
    usb_control_transfer(usb_dev_addr, &rst, 0, 0, 0);
    ehci_delay(200000);
    usb_clear_halt(ep_bulk_in  | 0x80);
    usb_clear_halt(ep_bulk_out);
    toggle_in  = 0;
    toggle_out = 0;
}

static int usb_msc_scsi_cmd(const uint8_t* cdb, uint8_t cdb_len, void* data, uint32_t data_len, int dir_in) {
    USB_MSC_CBW cbw;
    USB_MSC_CSW csw;

    mem_zero(&cbw, sizeof(cbw));
    cbw.dCBWSignature          = 0x43425355; // "USBC"
    cbw.dCBWTag                = cbw_tag++;
    cbw.dCBWDataTransferLength = data_len;
    cbw.bmCBWFlags             = dir_in ? 0x80 : 0x00;
    cbw.bCBWLUN                = 0;
    cbw.bCBWCBLength           = cdb_len;
    mem_copy(cbw.CBWCB, cdb, cdb_len);

    if (!usb_bulk_transfer(ep_bulk_out, ep_out_mps, &toggle_out, &cbw, 31, 0)) {
        usb_msc_bot_reset();
        return 0;
    }

    if (data_len > 0) {
        if (dir_in) {
            if (!usb_bulk_transfer(ep_bulk_in, ep_in_mps, &toggle_in, data, data_len, 1)) {
                usb_msc_bot_reset();
                return 0;
            }
        } else {
            if (!usb_bulk_transfer(ep_bulk_out, ep_out_mps, &toggle_out, data, data_len, 0)) {
                usb_msc_bot_reset();
                return 0;
            }
        }
    }

    if (!usb_bulk_transfer(ep_bulk_in, ep_in_mps, &toggle_in, &csw, 13, 1)) {
        // Retry reading CSW after clearing STALL
        if (!usb_bulk_transfer(ep_bulk_in, ep_in_mps, &toggle_in, &csw, 13, 1)) {
            usb_msc_bot_reset();
            return 0;
        }
    }

    if (csw.dCSWSignature != 0x53425355 || csw.bCSWStatus != 0) return 0;
    return 1;
}

int drv_usb_identify(uint8_t drive) {
    if (drive != 0 && drive != 0x80) return 0;
    return 1;
}
int drv_usb_read_sector(uint8_t drive, uint32_t lba, uint8_t* buf) {
    if (drive != 0 && drive != 0x80) return 0;

    uint32_t sec_per_blk = (block_size > 512 && (block_size % 512) == 0) ? (block_size / 512) : 1;
    uint32_t phys_lba    = lba / sec_per_blk;
    uint32_t offset      = (lba % sec_per_blk) * 512;
    uint32_t read_len    = sec_per_blk * 512;
    if (read_len > 4096) return 0;

    uint8_t cdb[10] = {
        0x28, 0x00,
        (uint8_t)((phys_lba >> 24) & 0xFF),
        (uint8_t)((phys_lba >> 16) & 0xFF),
        (uint8_t)((phys_lba >> 8)  & 0xFF),
        (uint8_t)(phys_lba & 0xFF),
        0x00, 0x00, 0x01, 0x00
    };

    uint8_t tmp[4096];
    uint8_t* target = (sec_per_blk == 1) ? buf : tmp;

    for (int retry = 0; retry < 3; retry++) {
        if (usb_msc_scsi_cmd(cdb, 10, target, read_len, 1)) {
            if (sec_per_blk > 1) {
                mem_copy(buf, tmp + offset, 512);
            }
            return 1;
        }
        ehci_delay(200000);
    }
    return 0;
}

int drv_usb_write_sector(uint8_t drive, uint32_t lba, const uint8_t* buf) {
    if (drive != 0 && drive != 0x80) return 0;
    uint8_t cdb[10] = {
        0x2A, 0x00,
        (uint8_t)((lba >> 24) & 0xFF),
        (uint8_t)((lba >> 16) & 0xFF),
        (uint8_t)((lba >> 8)  & 0xFF),
        (uint8_t)(lba & 0xFF),
        0x00, 0x00, 0x01, 0x00
    };

    for (int retry = 0; retry < 3; retry++) {
        if (usb_msc_scsi_cmd(cdb, 10, (void*)buf, 512, 0)) return 1;
        ehci_delay(200000);
    }
    return 0;
}

// ===========================================================================
// Enumeration of the device and SCSI configuration
// ===========================================================================
static int usb_enumerate_msc(void) {
    uint8_t dev_desc[18];
    mem_zero(dev_desc, sizeof(dev_desc));

    // 1. Read the first 8 bytes of the Device Descriptor (at address 0) to stabilize the bus
    USB_SETUP_PACKET get_dev = { 0x80, 0x06, (1U << 8) | 0, 0, 8 };
    if (!usb_control_transfer(0, &get_dev, dev_desc, 8, 1)) return 0x41;

    // 2. Assign USB address = 1
    USB_SETUP_PACKET set_addr = { 0x00, 0x05, 1, 0, 0 };
    if (!usb_control_transfer(0, &set_addr, 0, 0, 0)) return 0x42;
    ehci_delay(300000);
    usb_dev_addr = 1;

    // 3. Read the Configuration Descriptor header (9 bytes) to find out wTotalLength
    uint8_t cfg_hdr[9];
    mem_zero(cfg_hdr, sizeof(cfg_hdr));
    USB_SETUP_PACKET get_cfg_hdr = { 0x80, 0x06, (2U << 8) | 0, 0, 9 };
    if (!usb_control_transfer(usb_dev_addr, &get_cfg_hdr, cfg_hdr, 9, 1)) return 0x43;

    uint16_t total_len = cfg_hdr[2] | ((uint16_t)cfg_hdr[3] << 8);
    if (total_len < 9 || total_len > 256) total_len = 64;

    uint8_t cfg[256];
    mem_zero(cfg, sizeof(cfg));
    USB_SETUP_PACKET get_cfg_full = { 0x80, 0x06, (2U << 8) | 0, 0, total_len };
    if (!usb_control_transfer(usb_dev_addr, &get_cfg_full, cfg, total_len, 1)) return 0x44;

    uint8_t cfg_val = cfg[5];
    int found_msc = 0;
    uint16_t pos = 0;

    while (pos + 2 <= total_len) {
        uint8_t dlen  = cfg[pos];
        uint8_t dtype = cfg[pos + 1];
        if (dlen == 0) break;

        if (dtype == 4 && dlen >= 9) { // Interface Descriptor
            uint8_t iclass = cfg[pos + 5];
            uint8_t iproto = cfg[pos + 7];
            if (iclass == 0x08 && iproto == 0x50) { // Mass Storage + Bulk-Only
                found_msc     = 1;
                usb_iface_num = cfg[pos + 2];
                ep_bulk_in    = 0;
                ep_bulk_out   = 0;
            } else if (found_msc && ep_bulk_in && ep_bulk_out) {
                break; // Already found the required interface and its endpoints
            }
        } else if (dtype == 5 && dlen >= 7 && found_msc) { // Endpoint Descriptor
            uint8_t  ep_addr = cfg[pos + 2];
            uint8_t  ep_attr = cfg[pos + 3];
            uint16_t mps     = cfg[pos + 4] | ((uint16_t)cfg[pos + 5] << 8);

            if ((ep_attr & 0x03) == 2) { // Bulk
                if (ep_addr & 0x80) {
                    ep_bulk_in = ep_addr & 0x0F;
                    ep_in_mps  = mps ? mps : 512;
                } else {
                    ep_bulk_out = ep_addr & 0x0F;
                    ep_out_mps  = mps ? mps : 512;
                }
            }
        }
        pos += dlen;
    }

    if (!found_msc || !ep_bulk_in || !ep_bulk_out) return 0x45;

    // 4. Activate the configuration (SET_CONFIGURATION)
    USB_SETUP_PACKET set_cfg = { 0x00, 0x09, cfg_val, 0, 0 };
    if (!usb_control_transfer(usb_dev_addr, &set_cfg, 0, 0, 0)) return 0x46;
    ehci_delay(300000);

    // 5. Request GET_MAX_LUN (0xFE) and reset BOT
    USB_SETUP_PACKET get_lun = { 0xA1, 0xFE, 0, usb_iface_num, 1 };
    if (!usb_control_transfer(usb_dev_addr, &get_lun, &usb_max_lun, 1, 1)) usb_max_lun = 0;

    toggle_in  = 0;
    toggle_out = 0;

    // 6. SCSI initialization (INQUIRY -> TEST UNIT READY -> READ CAPACITY)
    uint8_t inq[36];
    uint8_t cdb_inq[6] = { 0x12, 0, 0, 0, 36, 0 };
    if (!usb_msc_scsi_cmd(cdb_inq, 6, inq, 36, 1)) return 0x47;

    uint8_t cdb_tur[6] = { 0x00, 0, 0, 0, 0, 0 };
    uint8_t cdb_req[6] = { 0x03, 0, 0, 0, 18, 0 };
    uint8_t sense[18];
    int ready = 0;

    for (int i = 0; i < 10; i++) {
        if (usb_msc_scsi_cmd(cdb_tur, 6, 0, 0, 0)) { ready = 1; break; }
        usb_msc_scsi_cmd(cdb_req, 6, sense, 18, 1);
        ehci_delay(500000);
    }
    if (!ready) return 0x48;

    uint8_t cap[8];
    uint8_t cdb_cap[10] = { 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    if (usb_msc_scsi_cmd(cdb_cap, 10, cap, 8, 1)) {
        block_size = ((uint32_t)cap[4] << 24) | ((uint32_t)cap[5] << 16) |
                     ((uint32_t)cap[6] <<  8) | (uint32_t)cap[7];
        if (block_size == 0) block_size = 512;
    }
    return 1;
}

// ===========================================================================
// Initialize the EHCI controller and Root Hub
// ===========================================================================
static void ehci_bios_handoff(uint8_t bus, uint8_t slot, uint8_t func) {
    uint8_t eecp = (uint8_t)((ehci_cap->hccparams >> 8) & 0xFF);
    int guard = 0; // Защита от бесконечного цикла на битых PCI-таблицах

    while (eecp >= 0x40 && guard++ < 16) {
        uint32_t cap = pci_read32(bus, slot, func, eecp);
        if (cap == 0xFFFFFFFF || cap == 0x00000000) break;

        if ((cap & 0xFF) == 0x01) { // USB Legacy Support Capability
            if (cap & (1U << 16)) {
                pci_write32(bus, slot, func, eecp, (cap & 0x00FFFFFFU) | (1U << 24));
                for (int i = 0; i < 2000000; i++) {
                    uint32_t v = pci_read32(bus, slot, func, eecp);
                    if (!(v & (1U << 16)) && (v & (1U << 24))) break;
                        __asm__ __volatile__("pause");
                    }
                }
            pci_write32(bus, slot, func, eecp + 4, 0xE0000000U);
            break;
        }

        eecp = (uint8_t)((cap >> 8) & 0xFF);
    }
}


static int ehci_probe_controller(uint8_t bus, uint8_t slot, uint8_t func, uint32_t bar0_phys, uint32_t plist_phys) {
    SYS_TABLE->vmm_map_mmio(bar0_phys, 0x1000);
    ehci_cap = (EHCI_CAP_REGS*)bar0_phys;
    ehci_op  = (EHCI_OP_REGS*)(bar0_phys + ehci_cap->caplength);

    ehci_bios_handoff(bus, slot, func);

    // Stop and completely reset the controller
    ehci_op->usbcmd &= ~EHCI_CMD_RUN;
    for (int i = 0; i < 1000000; i++) {
        if (ehci_op->usbsts & EHCI_STS_HALTED) break;
    }

    ehci_op->usbcmd |= EHCI_CMD_RESET;
    for (int i = 0; i < 1000000; i++) {
        if (!(ehci_op->usbcmd & EHCI_CMD_RESET)) break;
    }
    if (ehci_op->usbcmd & EHCI_CMD_RESET) return 0x20;

    ehci_op->usbintr          = 0;
    ehci_op->ctrldssegment    = 0;
    ehci_op->periodiclistbase = plist_phys;

    // Start the controller and capture ports
    ehci_op->usbcmd |= EHCI_CMD_RUN;
    for (int i = 0; i < 1000000; i++) {
        if (!(ehci_op->usbsts & EHCI_STS_HALTED)) break;
    }
    // Start the controller and capture ports
    ehci_op->usbcmd    |= EHCI_CMD_RUN;
    ehci_op->configflag = 1;
    ehci_delay(15000000); // ~100 ms for port routing from UHCI to EHCI on ICH7
    uint8_t n_ports = (uint8_t)(ehci_cap->hcsparams & 0x0F);
    if (n_ports > 16) n_ports = 16;

    // First, turn on power on all ports if PPC is supported
    if (ehci_cap->hcsparams & (1U << 4)) {
        for (uint8_t p = 0; p < n_ports; p++) {
            uint32_t sc = ehci_op->portsc[p];
            sc &= ~(EHCI_PORT_PE | EHCI_PORT_CSC | EHCI_PORT_PEC | EHCI_PORT_OCC);
            ehci_op->portsc[p] = sc | EHCI_PORT_POWER;
        }
        ehci_delay(15000000); // ~100 ms to stabilize port power supply
    }

    // Wait for a connected device to appear on any of the ports (up to ~500 ms after reboot)
    int any_connected = 0;
    for (int wait = 0; wait < 25; wait++) {
        for (uint8_t p = 0; p < n_ports; p++) {
            if (ehci_op->portsc[p] & EHCI_PORT_CCS) {
                any_connected = 1;
                break;
            }
        }
        if (any_connected) break;
        ehci_delay(3000000);
    }

    int last_err = 0x50;
    for (uint8_t p = 0; p < n_ports; p++) {
        uint32_t sc = ehci_op->portsc[p];

        if (!(sc & EHCI_PORT_CCS)) continue;
        if ((sc & EHCI_PORT_LS_MASK) == EHCI_PORT_LS_K) {
            ehci_op->portsc[p] = sc | EHCI_PORT_OWNER;
            continue;
        }

        // Port Reset - minimum 50 ms according to USB 2.0 specification
        sc &= ~(EHCI_PORT_PE | EHCI_PORT_CSC | EHCI_PORT_PEC | EHCI_PORT_OCC);
        ehci_op->portsc[p] = sc | EHCI_PORT_RESET;
        ehci_delay(10000000);
        ehci_op->portsc[p] &= ~EHCI_PORT_RESET;
        ehci_delay(5000000);

        if (ehci_op->portsc[p] & EHCI_PORT_PE) {
            int res = usb_enumerate_msc();
            if (res == 1) {
                if (!SYS_TABLE->ata_read_sector) {
                    SYS_TABLE->ata_identify     = drv_usb_identify;
                    SYS_TABLE->ata_read_sector  = drv_usb_read_sector;
                    SYS_TABLE->ata_write_sector = drv_usb_write_sector;
                }
                return 1;
            }
            last_err = res;
        }
    }
    return last_err;
}

int driver_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC) return 0x05;
    if (!SYS_TABLE->vmm_map_mmio || !SYS_TABLE->pmm_alloc_frame) return 0x10;

    // Allocate DMA pages once for all tested controllers
    dma_ctrl_phys = SYS_TABLE->pmm_alloc_frame();
    dma_data_phys = SYS_TABLE->pmm_alloc_frame();
    uint32_t plist_phys = SYS_TABLE->pmm_alloc_frame();
    if (!dma_ctrl_phys || !dma_data_phys || !plist_phys) return 0x30;

    SYS_TABLE->vmm_map_mmio(dma_ctrl_phys, 4096);
    SYS_TABLE->vmm_map_mmio(dma_data_phys, 4096);
    SYS_TABLE->vmm_map_mmio(plist_phys,    4096);

    mem_zero((void*)dma_ctrl_phys, 4096);
    mem_zero((void*)dma_data_phys, 4096);

    uint32_t* plist = (uint32_t*)plist_phys;
    for (int i = 0; i < 1024; i++) plist[i] = 1;

    int last_err = 0x10;

   // Loop through all EHCI controllers on the PCI bus (e.g. 00:1A.0 and 00:1D.0)
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t id = pci_read32((uint8_t)bus, slot, func, 0x00);
                if ((id & 0xFFFF) == 0xFFFF) { if (func == 0) break; continue; }

                uint32_t cr = pci_read32((uint8_t)bus, slot, func, 0x08);
                if (((cr >> 24) & 0xFF) == 0x0C &&
                    ((cr >> 16) & 0xFF) == 0x03 &&
                    ((cr >>  8) & 0xFF) == 0x20) {
                    uint32_t cmd = pci_read32((uint8_t)bus, slot, func, 0x04);
                    pci_write32((uint8_t)bus, slot, func, 0x04, cmd | 0x06);
                    uint32_t bar0_phys = pci_read32((uint8_t)bus, slot, func, 0x10) & 0xFFFFFF00;

                    if (bar0_phys) {
                        mem_zero((void*)dma_ctrl_phys, 4096);
                        mem_zero((void*)dma_data_phys, 4096);
                        for (int i = 0; i < 1024; i++) plist[i] = 1;
                        int res = ehci_probe_controller((uint8_t)bus, slot, func, bar0_phys, plist_phys);
                        if (res == 1) return 1;
                        last_err = res;
                    }
                }
            }
        }
    }

    return last_err;
}

