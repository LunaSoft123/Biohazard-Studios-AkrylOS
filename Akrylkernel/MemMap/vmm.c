#include "vmm.h"
#include "pmm.h"

#define SCRATCH_PD_VADDR 0x07FFE000
#define SCRATCH_PT_VADDR 0x07FFF000

static uint32_t kernel_pd_phys  = 0;
static uint32_t current_pd_phys = 0;

static void zero_page(void* ptr) {
    uint32_t* p = (uint32_t*)ptr;
    for (int i = 0; i != 1024; i++) p[i] = 0;
}

static inline void vmm_flush_tlb(uint32_t virt_addr) {
    __asm__ __volatile__("invlpg (%0)" : : "r"(virt_addr) : "memory");
}

static uint32_t* map_scratch_pd(uint32_t phys_addr, uint32_t* saved_pte) {
    uint32_t* kpd = (uint32_t*)kernel_pd_phys;
    uint32_t* scratch_pt = (uint32_t*)(kpd[31] & 0xFFFFF000);
    *saved_pte = scratch_pt[1022];
    scratch_pt[1022] = (phys_addr & 0xFFFFF000) | PAGE_PRESENT | PAGE_RW;
    vmm_flush_tlb(SCRATCH_PD_VADDR);
    return (uint32_t*)SCRATCH_PD_VADDR;
}

static void unmap_scratch_pd(uint32_t saved_pte) {
    uint32_t* kpd = (uint32_t*)kernel_pd_phys;
    uint32_t* scratch_pt = (uint32_t*)(kpd[31] & 0xFFFFF000);
    scratch_pt[1022] = saved_pte;
    vmm_flush_tlb(SCRATCH_PD_VADDR);
}

static uint32_t* map_scratch_pt(uint32_t phys_addr, uint32_t* saved_pte) {
    uint32_t* kpd = (uint32_t*)kernel_pd_phys;
    uint32_t* scratch_pt = (uint32_t*)(kpd[31] & 0xFFFFF000);
    *saved_pte = scratch_pt[1023];
    scratch_pt[1023] = (phys_addr & 0xFFFFF000) | PAGE_PRESENT | PAGE_RW;
    vmm_flush_tlb(SCRATCH_PT_VADDR);
    return (uint32_t*)SCRATCH_PT_VADDR;
}

static void unmap_scratch_pt(uint32_t saved_pte) {
    uint32_t* kpd = (uint32_t*)kernel_pd_phys;
    uint32_t* scratch_pt = (uint32_t*)(kpd[31] & 0xFFFFF000);
    scratch_pt[1023] = saved_pte;
    vmm_flush_tlb(SCRATCH_PT_VADDR);
}

void vmm_init(uint32_t kernel_end_addr) {
    (void)kernel_end_addr;

    uint32_t pd_phys = pmm_alloc_frame();
    if (!pd_phys) return;

    kernel_pd_phys  = pd_phys;
    current_pd_phys = pd_phys;

    uint32_t* kpd = (uint32_t*)kernel_pd_phys;
    zero_page(kpd);

    for (uint32_t pd_idx = 0; pd_idx != 32; pd_idx++) {
        uint32_t pt_phys = pmm_alloc_frame();
        if (!pt_phys) break;

        uint32_t* pt = (uint32_t*)pt_phys;
        for (uint32_t pt_idx = 0; pt_idx != 1024; pt_idx++) {
            uint32_t phys = (pd_idx << 22) | (pt_idx << 12);
            pt[pt_idx] = phys | PAGE_PRESENT | PAGE_RW;
        }
        kpd[pd_idx] = pt_phys | PAGE_PRESENT | PAGE_RW;
    }

    __asm__ __volatile__(
        "mov %0, %%cr3\n\t"
        "mov %%cr0, %%eax\n\t"
        "or $0x80000000, %%eax\n\t"
        "mov %%eax, %%cr0\n\t"
        : : "r"(kernel_pd_phys) : "eax", "memory"
    );
}

void vmm_map_page(uint32_t virt_addr, uint32_t phys_addr, uint32_t flags) {
    if (!current_pd_phys) return;

    uint32_t pd_idx = (virt_addr >> 22) & 0x3FF;
    uint32_t pt_idx = (virt_addr >> 12) & 0x3FF;

    uint32_t saved_pd_pte = 0;
    uint32_t* pd = map_scratch_pd(current_pd_phys, &saved_pd_pte);
    uint32_t pde = pd[pd_idx];

    uint32_t pt_phys;
    if (!(pde & PAGE_PRESENT)) {
        pt_phys = pmm_alloc_frame();
        if (!pt_phys) {
            unmap_scratch_pd(saved_pd_pte);
            return;
        }

        pd[pd_idx] = pt_phys | PAGE_PRESENT | PAGE_RW | (flags & PAGE_USER);

        if ((pd_idx < 256 || pd_idx >= 512) && current_pd_phys != kernel_pd_phys) {
            uint32_t saved_kpd_pte = 0;
            uint32_t* kpd = map_scratch_pt(kernel_pd_phys, &saved_kpd_pte);
            kpd[pd_idx] = pd[pd_idx];
            unmap_scratch_pt(saved_kpd_pte);
        }
        unmap_scratch_pd(saved_pd_pte);;

        uint32_t saved_pt_pte = 0;
        uint32_t* pt = map_scratch_pt(pt_phys, &saved_pt_pte);
        zero_page(pt);
        pt[pt_idx] = (phys_addr & 0xFFFFF000) | (flags & 0xFFF) | PAGE_PRESENT;
        unmap_scratch_pt(saved_pt_pte);
    } else {
        if ((flags & PAGE_USER) && !(pde & PAGE_USER)) {
            pd[pd_idx] |= PAGE_USER;
        }
        pt_phys = pde & 0xFFFFF000;
        unmap_scratch_pd(saved_pd_pte);

        uint32_t saved_pt_pte = 0;
        uint32_t* pt = map_scratch_pt(pt_phys, &saved_pt_pte);
        pt[pt_idx] = (phys_addr & 0xFFFFF000) | (flags & 0xFFF) | PAGE_PRESENT;
        unmap_scratch_pt(saved_pt_pte);
    }

    vmm_flush_tlb(virt_addr);
}

void vmm_unmap_page(uint32_t virt_addr) {
    if (!current_pd_phys) return;

    uint32_t pd_idx = (virt_addr >> 22) & 0x3FF;
    uint32_t pt_idx = (virt_addr >> 12) & 0x3FF;

    uint32_t saved_pd_pte = 0;
    uint32_t* pd = map_scratch_pd(current_pd_phys, &saved_pd_pte);
    uint32_t pde = pd[pd_idx];
    unmap_scratch_pd(saved_pd_pte);

    if (!(pde & PAGE_PRESENT)) return;

    uint32_t saved_pt_pte = 0;
    uint32_t* pt = map_scratch_pt(pde & 0xFFFFF000, &saved_pt_pte);
    pt[pt_idx] = 0;
    unmap_scratch_pt(saved_pt_pte);

    vmm_flush_tlb(virt_addr);
}

void* vmm_alloc_pages(uint32_t virt_addr, uint32_t count, uint32_t flags) {
    if (!count) return 0;

    uint32_t start = virt_addr & 0xFFFFF000;
    for (uint32_t i = 0; i != count; i++) {
        uint32_t phys = pmm_alloc_frame();
        if (!phys) return 0;
        vmm_map_page(start + i * PAGE_SIZE, phys, flags);
    }
    return (void*)start;
}

void vmm_free_pages(uint32_t virt_addr, uint32_t count) {
    uint32_t start = virt_addr & 0xFFFFF000;
    for (uint32_t i = 0; i != count; i++) {
        uint32_t v = start + i * PAGE_SIZE;
        uint32_t phys = vmm_get_phys_addr(v);
        if (phys) {
            pmm_free_frame(phys);
            vmm_unmap_page(v);
        }
    }
}

void vmm_map_mmio(uint32_t phys_addr, uint32_t size) {
    if (size == 0) return;
    uint32_t start  = phys_addr & 0xFFFFF000;
    uint32_t offset = phys_addr & 0x00000FFF;
    uint32_t pages  = (offset + size + PAGE_SIZE - 1) / PAGE_SIZE;

    for (uint32_t i = 0; i != pages; i++) {
        uint32_t addr = start + i * PAGE_SIZE;
        vmm_map_page(addr, addr, PAGE_PRESENT | PAGE_RW | PAGE_USER | PAGE_NOCACHE);
    }
}

uint32_t vmm_get_phys_addr(uint32_t virt_addr) {
    if (!current_pd_phys) return 0;

    uint32_t pd_idx = (virt_addr >> 22) & 0x3FF;
    uint32_t pt_idx = (virt_addr >> 12) & 0x3FF;

    uint32_t saved_pd_pte = 0;
    uint32_t* pd = map_scratch_pd(current_pd_phys, &saved_pd_pte);
    uint32_t pde = pd[pd_idx];
    unmap_scratch_pd(saved_pd_pte);

    if (!(pde & PAGE_PRESENT)) return 0;

    uint32_t saved_pt_pte = 0;
    uint32_t* pt = map_scratch_pt(pde & 0xFFFFF000, &saved_pt_pte);
    uint32_t pte = pt[pt_idx];
    unmap_scratch_pt(saved_pt_pte);

    if (!(pte & PAGE_PRESENT)) return 0;
    return (pte & 0xFFFFF000) | (virt_addr & 0xFFF);
}

uint32_t vmm_create_address_space(void) {
    uint32_t new_pd_phys = pmm_alloc_frame();
    if (!new_pd_phys) return 0;

    uint32_t saved_pd_pte = 0;
    uint32_t saved_pt_pte = 0;
    uint32_t* new_pd = map_scratch_pd(new_pd_phys, &saved_pd_pte);
    uint32_t* kpd    = map_scratch_pt(kernel_pd_phys, &saved_pt_pte);

    // 0..255 (kernel, heap, drivers 0..1 GB) -> copy
    for (int i = 0; i != 256; i++) {
        new_pd[i] = kpd[i];
    }
    // 256..263 (isolated program space 0x40000000..0x41FFFFFF) -> clear
    // 264..511 (possible PCI MMIO BARs of 1..2 GB) -> copy from kernel
    for (int i = 256; i != 512; i++) {
        new_pd[i] = (i < 264) ? 0 : kpd[i];
    }
    // 512..1023 (PCI MMIO, SATA 0xFD5FF000, ACPI, VBE 2..4 GB) -> copy
    for (int i = 512; i != 1024; i++) {
        new_pd[i] = kpd[i];
    }

    unmap_scratch_pt(saved_pt_pte);
    unmap_scratch_pd(saved_pd_pte);
    return new_pd_phys;
}

uint32_t vmm_switch_address_space(uint32_t new_pd_phys) {
    uint32_t old_pd_phys = current_pd_phys;
    current_pd_phys = new_pd_phys;
    __asm__ __volatile__("mov %0, %%cr3" : : "r"(new_pd_phys) : "memory");
    return old_pd_phys;
}

void vmm_destroy_address_space(uint32_t pd_phys) {
    if (!pd_phys || pd_phys == kernel_pd_phys) return;

    uint32_t user_pts[256];
    uint32_t saved_pd_pte = 0;
    uint32_t* pd = map_scratch_pd(pd_phys, &saved_pd_pte);
    for (int i = 0; i != 256; i++) {
        user_pts[i] = pd[256 + i];
    }
    unmap_scratch_pd(saved_pd_pte);

    for (int i = 0; i != 256; i++) {
        if (user_pts[i] & PAGE_PRESENT) {
            uint32_t pt_phys = user_pts[i] & 0xFFFFF000;
            uint32_t saved_pt_pte = 0;
            uint32_t* pt = map_scratch_pt(pt_phys, &saved_pt_pte);

            for (int j = 0; j != 1024; j++) {
                if (pt[j] & PAGE_PRESENT) {
                    pmm_free_frame(pt[j] & 0xFFFFF000);
                }
            }
            unmap_scratch_pt(saved_pt_pte);
            pmm_free_frame(pt_phys);
        }
    }

    pmm_free_frame(pd_phys);
}
