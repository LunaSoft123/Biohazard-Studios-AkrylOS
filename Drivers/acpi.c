#include <stdint.h>
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

#pragma pack(push, 1)
typedef struct {
    char     signature[8]; // "RSD PTR "
    uint8_t  checksum;
    char     oem_id[6];
    uint8_t  revision;
    uint32_t rsdt_addr;
} RSDP_Descriptor;

typedef struct {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} ACPI_SDT_Header;

typedef struct {
    ACPI_SDT_Header hdr;
    uint32_t firmware_ctrl;
    uint32_t dsdt;
    uint8_t  reserved;
    uint8_t  preferred_pm_profile;
    uint16_t sci_interrupt;
    uint32_t smi_command_port;
    uint8_t  acpi_enable;
    uint8_t  acpi_disable;
    uint8_t  s4bios_req;
    uint8_t  pstate_control;
    uint32_t pm1a_event_block;
    uint32_t pm1b_event_block;
    uint32_t pm1a_control_block;
    uint32_t pm1b_control_block;
} FADT_Table;
#pragma pack(pop)

static uint16_t pm1a_cnt = 0;
static uint16_t pm1b_cnt = 0;
static uint16_t slp_typa = 0;
static uint16_t slp_typb = 0;
static const uint16_t slp_en = (1U << 13);
static int acpi_ready = 0;

static int sig_eq(const char* a, const char* b, int len) {
    for (int i = 0; i < len; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

// Safely connect the physical ACPI table to virtual memory
static ACPI_SDT_Header* map_acpi_table(uint32_t phys_addr) {
    if (!phys_addr || !SYS_TABLE->vmm_map_mmio) return 0;

    // First we map 2 pages (8 KB) to ensure that the header is read even at the page boundary
    SYS_TABLE->vmm_map_mmio(phys_addr, 8192);
    ACPI_SDT_Header* hdr = (ACPI_SDT_Header*)phys_addr;

    if (hdr->length == 0 || hdr->length > 0x100000) return 0;
    if (hdr->length > 8192) {
        SYS_TABLE->vmm_map_mmio(phys_addr, hdr->length + 4096);
    }
    return hdr;
}

static RSDP_Descriptor* find_rsdp(void) {
    // Search in BIOS ROM area (0x000E0000 .. 0x000FFFFF, already mapped 1:1)
    for (uint32_t addr = 0x000E0000; addr < 0x00100000; addr += 16) {
        RSDP_Descriptor* r = (RSDP_Descriptor*)addr;
        if (!sig_eq(r->signature, "RSD PTR ", 8)) continue;

        uint8_t sum = 0;
        const uint8_t* bytes = (const uint8_t*)r;
        for (int i = 0; i < 20; i++) sum += bytes[i];
        if (sum == 0) return r;
    }
    return 0;
}

static void parse_s5_from_dsdt(ACPI_SDT_Header* dsdt) {
    if (!dsdt || !sig_eq(dsdt->signature, "DSDT", 4)) return;

    uint8_t* ptr = (uint8_t*)dsdt + sizeof(ACPI_SDT_Header);
    uint8_t* end = (uint8_t*)dsdt + dsdt->length - 4;

    while (ptr < end) {
        if (sig_eq((const char*)ptr, "_S5_", 4)) {
            ptr += 5; // Skip "_S5_" and packet OpCode (0x12)
            ptr += ((*ptr & 0xC0) >> 6) + 2; // Skip the packet length and number of elements
            if (*ptr == 0x0A) ptr++; // BytePrefix
            slp_typa = (uint16_t)(*ptr << 10);
            ptr++;
            if (*ptr == 0x0A) ptr++;
            slp_typb = (uint16_t)(*ptr << 10);
            return;
        }
        ptr++;
    }
}

void acpi_shutdown(void) {
    if (acpi_ready && pm1a_cnt != 0) {
        outw(pm1a_cnt, slp_typa | slp_en);
        if (pm1b_cnt != 0) outw(pm1b_cnt, slp_typb | slp_en);
    }

    // Reserved ACPI ports for virtual machines (QEMU / Bochs / VirtualBox / VMware)
    outw(0x604,  0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);

    __asm__ __volatile__("cli");
    while (1) __asm__ __volatile__("hlt");
}

int driver_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC) return 0;

    acpi_ready = 0;
    RSDP_Descriptor* rsdp = find_rsdp();
    if (!rsdp || !rsdp->rsdt_addr) return 0;

    ACPI_SDT_Header* rsdt = map_acpi_table(rsdp->rsdt_addr);
    if (!rsdt || !sig_eq(rsdt->signature, "RSDT", 4)) return 0;

    uint32_t entries = (rsdt->length - sizeof(ACPI_SDT_Header)) / 4;
    uint32_t* ptrs   = (uint32_t*)((uint8_t*)rsdt + sizeof(ACPI_SDT_Header));

    for (uint32_t i = 0; i < entries; i++) {
        if (!ptrs[i]) continue;

        ACPI_SDT_Header* sdt = map_acpi_table(ptrs[i]);
        if (!sdt || !sig_eq(sdt->signature, "FACP", 4)) continue;

        FADT_Table* fadt = (FADT_Table*)sdt;
        pm1a_cnt = (uint16_t)fadt->pm1a_control_block;
        pm1b_cnt = (uint16_t)fadt->pm1b_control_block;

        if (fadt->dsdt != 0) {
            ACPI_SDT_Header* dsdt = map_acpi_table(fadt->dsdt);
            parse_s5_from_dsdt(dsdt);
        }

        if (pm1a_cnt != 0) {
            acpi_ready = 1;
            SYS_TABLE->hal_shutdown = acpi_shutdown;
            return 1;
        }
    }

    return 0;
}
