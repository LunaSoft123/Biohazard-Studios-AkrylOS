#include "kheap.h"
#include "vmm.h"
#include "pmm.h"

#define HEAP_MAGIC 0x4B484541 // "KHEA"

typedef struct HeapBlock {
    uint32_t magic;
    uint32_t size;           // Block data size (excluding header)
    uint8_t  is_free;
    uint8_t  reserved[3];
    struct HeapBlock* next;
    struct HeapBlock* prev;
} HeapBlock;

static HeapBlock* heap_head = 0;
static uint32_t   heap_end_virt = 0;

// Expanding the heap by allocating new virtual pages via the VMM
static int kheap_expand(uint32_t min_bytes) {
    uint32_t pages = (min_bytes + sizeof(HeapBlock) + PAGE_SIZE - 1) / PAGE_SIZE;
    if (pages < 4) pages = 4; // Minimum 16 KB at a time

    void* new_mem = vmm_alloc_pages(heap_end_virt, pages, PAGE_PRESENT | PAGE_RW);
    if (!new_mem) return 0;

    HeapBlock* block = (HeapBlock*)heap_end_virt;
    block->magic   = HEAP_MAGIC;
    block->size    = (pages * PAGE_SIZE) - sizeof(HeapBlock);
    block->is_free = 1;
    block->next    = 0;
    block->prev    = 0;

    heap_end_virt += pages * PAGE_SIZE;

    if (!heap_head) {
        heap_head = block;
    } else {
        HeapBlock* curr = heap_head;
        while (curr->next) curr = curr->next;
        curr->next = block;
        block->prev = curr;

        // If the previous block is free, coalesce them.
        if (curr->is_free) {
            curr->size += sizeof(HeapBlock) + block->size;
            curr->next = block->next;
        }
    }
    return 1;
}

void kheap_init(uint32_t start_virt_addr, uint32_t initial_pages) {
    heap_head = 0;
    heap_end_virt = start_virt_addr & 0xFFFFF000;
    kheap_expand(initial_pages * PAGE_SIZE);
}

void* kmalloc(size_t size) {
    if (size == 0) return 0;
    // Align the size to 16 bytes (for SSE and structures)
    uint32_t aligned_size = (size + 15) & ~15;

    HeapBlock* curr = heap_head;
    while (curr) {
        if (curr->is_free && curr->size >= aligned_size) {
            // If the block is much larger than needed, we split it into two
            if (curr->size >= aligned_size + sizeof(HeapBlock) + 32) {
                HeapBlock* split = (HeapBlock*)((uint8_t*)curr + sizeof(HeapBlock) + aligned_size);
                split->magic   = HEAP_MAGIC;
                split->size    = curr->size - aligned_size - sizeof(HeapBlock);
                split->is_free = 1;
                split->next    = curr->next;
                split->prev    = curr;

                if (curr->next) curr->next->prev = split;
                curr->next = split;
                curr->size = aligned_size;
            }
            curr->is_free = 0;
            return (void*)((uint8_t*)curr + sizeof(HeapBlock));
        }
        if (!curr->next) {
            // We've reached the end of the heap - we're requesting more pages from the VMM.
            if (!kheap_expand(aligned_size)) return 0;
        }
        curr = curr->next;
    }
    return 0;
}

void* kmalloc_aligned(size_t size, uint32_t align) {
    if (align <= 16) return kmalloc(size);
    // Allocate with a margin for alignment and save the original pointer before the block
    void* raw = kmalloc(size + align + sizeof(void*));
    if (!raw) return 0;

    uint32_t addr = (uint32_t)raw + sizeof(void*);
    uint32_t aligned = (addr + align - 1) & ~(align - 1);
    ((void**)aligned)[-1] = raw;
    return (void*)aligned;
}

void kfree(void* ptr) {
    if (!ptr) return;
    HeapBlock* block = (HeapBlock*)((uint8_t*)ptr - sizeof(HeapBlock));
    if (block->magic != HEAP_MAGIC) return; // Heap corruption protection

    block->is_free = 1;

    // Merge with the next free block
    if (block->next && block->next->is_free) {
        block->size += sizeof(HeapBlock) + block->next->size;
        block->next = block->next->next;
        if (block->next) block->next->prev = block;
    }

    // Merge with the previous free block
    if (block->prev && block->prev->is_free) {
        block->prev->size += sizeof(HeapBlock) + block->size;
        block->prev->next = block->next;
        if (block->next) block->next->prev = block->prev;
    }
}
