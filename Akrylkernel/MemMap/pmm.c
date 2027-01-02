#include "pmm.h"

// 4GB bitmap (128KB in the kernel's .bss section)
// Bit = 1: Page is occupied or reserved
// Bit = 0: Page is free
#define pmm_bitmap ((uint32_t*)0x00800000)

static uint32_t total_usable_pages = 0;
static uint32_t used_pages = TOTAL_PAGES_4GB;

static inline void bitmap_set(uint32_t frame) {
    pmm_bitmap[frame / 32] |= (1U << (frame % 32));
}

static inline void bitmap_clear(uint32_t frame) {
    pmm_bitmap[frame / 32] &= ~(1U << (frame % 32));
}

static inline int bitmap_test(uint32_t frame) {
    return (pmm_bitmap[frame / 32] & (1U << (frame % 32))) != 0;
}

void pmm_mark_region_used(uint32_t base, uint32_t size) {
    uint32_t start_frame = base / PAGE_SIZE;
    uint32_t end_frame = (base + size + PAGE_SIZE - 1) / PAGE_SIZE;
    if (end_frame > TOTAL_PAGES_4GB) end_frame = TOTAL_PAGES_4GB;

    for (uint32_t f = start_frame; f < end_frame; f++) {
        if (!bitmap_test(f)) {
            bitmap_set(f);
            used_pages++;
        }
    }
}

void pmm_mark_region_free(uint32_t base, uint32_t size) {
    uint32_t start_frame = (base + PAGE_SIZE - 1) / PAGE_SIZE;
    uint32_t end_frame = (base + size) / PAGE_SIZE;
    if (end_frame > TOTAL_PAGES_4GB) end_frame = TOTAL_PAGES_4GB;

    for (uint32_t f = start_frame; f < end_frame; f++) {
        if (bitmap_test(f)) {
            bitmap_clear(f);
            if (used_pages > 0) used_pages--;
        }
    }
}

void pmm_init(E820Entry* map, uint32_t count, uint32_t kernel_end_phys) {
    // 1. By default, mark ALL 4 GB as occupied (safe mode)
    for (uint32_t i = 0; i < BITMAP_SIZE; i++) {
        pmm_bitmap[i] = 0xFFFFFFFF;
    }
    used_pages = TOTAL_PAGES_4GB;
    total_usable_pages = 0;

    // 2. Open only Usable RAM regions (type == 1) within 4 GB
    for (uint32_t i = 0; i < count; i++) {
        if (map[i].type != 1) continue;
        if (map[i].base >= MAX_MEMORY_4GB) continue;

        uint64_t base = map[i].base;
        uint64_t len  = map[i].length;
        if (base + len > MAX_MEMORY_4GB) {
            len = MAX_MEMORY_4GB - base;
        }

        pmm_mark_region_free((uint32_t)base, (uint32_t)len);
    }

    total_usable_pages = TOTAL_PAGES_4GB - used_pages;
    if (total_usable_pages == 0) {
        pmm_mark_region_free(0x01000000, 0x03000000);
        total_usable_pages = TOTAL_PAGES_4GB - used_pages;
    }

    // 3. Hard-reserve the first megabyte (0x00000000 - 0x00100000)
    pmm_mark_region_used(0x00000000, 0x00100000);

    // 4. Reserve the area of ​​the kernel itself (from 1 MB to kernel_end_phys, but no more than 16 MB)
    if (kernel_end_phys > 0x01000000) {
        kernel_end_phys = 0x01000000;
    }
    if (kernel_end_phys > 0x00100000) {
        pmm_mark_region_used(0x00100000, kernel_end_phys - 0x00100000);
    }
    // 5. Hard-reserve the pmm_bitmap array itself (0x00800000, 128 KB)!
    pmm_mark_region_used(0x00800000, BITMAP_SIZE * sizeof(uint32_t));

    total_usable_pages = TOTAL_PAGES_4GB - used_pages;
    if (total_usable_pages == 0) {
        pmm_mark_region_used(0x00800000, 0x00020000);
        total_usable_pages = TOTAL_PAGES_4GB - used_pages;
    }
}

uint32_t pmm_alloc_frame(void) {
    for (uint32_t i = 0; i < BITMAP_SIZE; i++) {
        if (pmm_bitmap[i] != 0xFFFFFFFF) {
            for (uint32_t bit = 0; bit < 32; bit++) {
                if (!(pmm_bitmap[i] & (1U << bit))) {
                    uint32_t frame = i * 32 + bit;
                    bitmap_set(frame);
                    used_pages++;
                    return frame * PAGE_SIZE;
                }
            }
        }
    }
    return 0; // Out of Memory
}

uint32_t pmm_alloc_frames(uint32_t count) {
    if (count == 0) return 0;
    uint32_t consecutive = 0;
    uint32_t start_frame = 0;

    for (uint32_t f = 256; f < TOTAL_PAGES_4GB; f++) { // Looking for more than 1 MB
        if (!bitmap_test(f)) {
            if (consecutive == 0) start_frame = f;
            consecutive++;
            if (consecutive == count) {
                for (uint32_t k = 0; k < count; k++) {
                    bitmap_set(start_frame + k);
                    used_pages++;
                }
                return start_frame * PAGE_SIZE;
            }
        } else {
            consecutive = 0;
        }
    }
    return 0;
}

void pmm_free_frame(uint32_t phys_addr) {
    uint32_t frame = phys_addr / PAGE_SIZE;
    if (frame < 256 || frame >= TOTAL_PAGES_4GB) return; // Protect the lower 1 MB
    if (bitmap_test(frame)) {
        bitmap_clear(frame);
        if (used_pages > 0) used_pages--;
    }
}

uint32_t pmm_get_total_ram_kb(void) {
    return total_usable_pages * 4;
}

uint32_t pmm_get_free_ram_kb(void) {
    return (TOTAL_PAGES_4GB - used_pages) * 4;
}
