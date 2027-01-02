#ifndef KHEAP_H
#define KHEAP_H

#include <stdint.h>
#include <stddef.h>

void  kheap_init(uint32_t start_virt_addr, uint32_t initial_pages);
void* kmalloc(size_t size);
void* kmalloc_aligned(size_t size, uint32_t align);
void  kfree(void* ptr);

#endif
