#include "pci.h"
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC
#define MAX_PCI_DEVICES 32

static PciDevice pci_devices[MAX_PCI_DEVICES] = {{0}};
static int pci_count = 0;

uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
                    ((uint32_t)func << 8) | (offset & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
                    ((uint32_t)func << 8) | (offset & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    outl(PCI_CONFIG_DATA, val);
}

int pci_get_count(void) {
    return pci_count;
}

int pci_get_device(int index, PciDevice* out_dev) {
    if (index < 0 || index >= pci_count || !out_dev) return 0;
    *out_dev = pci_devices[index];
    return 1;
}

int pci_find_class(uint8_t class_code, uint8_t subclass, PciDevice* out_dev) {
    for (int i = 0; i < pci_count; i++) {
        if (pci_devices[i].class_code == class_code && pci_devices[i].subclass == subclass) {
            if (out_dev) *out_dev = pci_devices[i];
            return 1;
        }
    }
    return 0;
}

int driver_main(void) {
    pci_count = 0;

    for (int bus = 0; bus < 256; bus++) {
        for (int slot = 0; slot < 32; slot++) {
            uint32_t id = pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x00);
            if ((id & 0xFFFF) == 0xFFFF) continue;

            uint32_t hdr = pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x0C);
            int max_func = ((hdr >> 16) & 0x80) ? 8 : 1;

            for (int func = 0; func < max_func; func++) {
                if (pci_count >= MAX_PCI_DEVICES) return 1;

                uint32_t fid = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x00);
                uint16_t vendor = (uint16_t)(fid & 0xFFFF);
                if (vendor == 0xFFFF || vendor == 0x0000) continue;

                uint32_t cls = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x08);

                PciDevice* dev  = &pci_devices[pci_count++];
                dev->bus        = (uint8_t)bus;
                dev->slot       = (uint8_t)slot;
                dev->func       = (uint8_t)func;
                dev->vendor_id  = vendor;
                dev->device_id  = (uint16_t)((fid >> 16) & 0xFFFF);
                dev->prog_if    = (uint8_t)((cls >> 8) & 0xFF);
                dev->subclass   = (uint8_t)((cls >> 16) & 0xFF);
                dev->class_code = (uint8_t)((cls >> 24) & 0xFF);
                dev->bar0       = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x10);
                dev->bar5       = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x24);
            }
        }
    }

    return (pci_count > 0) ? 1 : 0;
}
