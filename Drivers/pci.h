#ifndef DRV_PCI_H
#define DRV_PCI_H

#include <stdint.h>

typedef struct {
    uint8_t  bus;
    uint8_t  slot;
    uint8_t  func;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t  class_code;
    uint8_t  subclass;
    uint8_t  prog_if;
    uint32_t bar0;
    uint32_t bar5;
} PciDevice;

uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
void     pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val);
int      pci_get_count(void);
int      pci_get_device(int index, PciDevice* out_dev);
int      pci_find_class(uint8_t class_code, uint8_t subclass, PciDevice* out_dev);
int      driver_main(void);

#endif
