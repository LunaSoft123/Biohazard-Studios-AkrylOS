#ifndef PMM_H
#define PMM_H

#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE       4096
#define MAX_MEMORY_4GB  0x100000000ULL
#define TOTAL_PAGES_4GB 1048576        // 4 GB / 4096 bytes
#define BITMAP_SIZE     (TOTAL_PAGES_4GB / 32) // 32768 uint32_t = 128 KB

#pragma pack(push, 1)
typedef struct {
    uint64_t base;
    uint64_t length;
    uint32_t type;   // 1 = Usable RAM
    uint32_t acpi;
} E820Entry;
#pragma pack(pop)

void     pmm_init(E820Entry* map, uint32_t count, uint32_t kernel_end_phys);
uint32_t pmm_alloc_frame(void);
void     pmm_free_frame(uint32_t phys_addr);
uint32_t pmm_alloc_frames(uint32_t count); // Contiguous physical pages (for DMA/modules)
void     pmm_mark_region_used(uint32_t base, uint32_t size);
void     pmm_mark_region_free(uint32_t base, uint32_t size);

uint32_t pmm_get_total_ram_kb(void);
uint32_t pmm_get_free_ram_kb(void);

#endif
