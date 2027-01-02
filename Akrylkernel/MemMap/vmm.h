#ifndef VMM_H
#define VMM_H

#include <stdint.h>

#define PAGE_SIZE      4096
#define PAGE_PRESENT   0x01
#define PAGE_RW        0x02
#define PAGE_USER      0x04
#define PAGE_NOCACHE   0x10

void     vmm_init(uint32_t kernel_end_addr);
void     vmm_map_page(uint32_t virt_addr, uint32_t phys_addr, uint32_t flags);
void     vmm_unmap_page(uint32_t virt_addr);
void*    vmm_alloc_pages(uint32_t virt_addr, uint32_t count, uint32_t flags);
void     vmm_free_pages(uint32_t virt_addr, uint32_t count);
void     vmm_map_mmio(uint32_t phys_addr, uint32_t size);
uint32_t vmm_get_phys_addr(uint32_t virt_addr);

// Изолированные адресные пространства (CR3) для процессов
uint32_t vmm_create_address_space(void);
uint32_t vmm_switch_address_space(uint32_t new_pd_phys);
void     vmm_destroy_address_space(uint32_t pd_phys);

#endif
