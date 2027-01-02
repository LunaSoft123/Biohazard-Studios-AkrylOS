#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#pragma pack(push, 1)
typedef struct {
    char     name[11];
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t fst_clus_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t fst_clus_lo;
    uint32_t file_size;
} FAT32_DirEntry;

typedef struct {
    uint8_t  boot_ind;
    uint8_t  start_chs[3];
    uint8_t  os_type;
    uint8_t  end_chs[3];
    uint32_t start_lba;
    uint32_t size_lba;
} MBR_PartEntry;

typedef struct {
    uint8_t       boot_code[446];
    MBR_PartEntry parts[4];
    uint16_t      signature;
} ProtectiveMBR;

typedef struct {
    char     signature[8];
    uint32_t revision;
    uint32_t header_size;
    uint32_t header_crc32;
    uint32_t reserved;
    uint64_t my_lba;
    uint64_t alternate_lba;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint8_t  disk_guid[16];
    uint64_t part_entry_lba;
    uint32_t num_part_entries;
    uint32_t size_of_part_entry;
    uint32_t part_entry_crc32;
    uint8_t  pad[420];
} GPT_Header;

typedef struct {
    uint8_t  type_guid[16];
    uint8_t  unique_guid[16];
    uint64_t start_lba;
    uint64_t end_lba;
    uint64_t attributes;
    uint16_t name[36];
} GPT_PartEntry;

typedef struct {
    uint8_t  jmp[3];
    char     oem[8];
    uint16_t bytes_per_sec;
    uint8_t  sec_per_clus;
    uint16_t rsvd_sec_cnt;
    uint8_t  num_fats;
    uint16_t root_ent_cnt;
    uint16_t tot_sec16;
    uint8_t  media;
    uint16_t fat_sz16;
    uint16_t sec_per_trk;
    uint16_t num_heads;
    uint32_t hidd_sec;
    uint32_t tot_sec32;
    uint32_t fat_sz32;
    uint16_t ext_flags;
    uint16_t fs_ver;
    uint32_t root_clus;
    uint16_t fs_info;
    uint16_t bk_boot_sec;
    uint8_t  reserved[12];
    uint8_t  drv_num;
    uint8_t  reserved1;
    uint8_t  boot_sig;
    uint32_t vol_id;
    char     vol_lab[11];
    char     fil_sys_type[8];
    uint8_t  boot_code[420];
    uint16_t trail_sig;
} FAT32_VBR;
#pragma pack(pop)

static uint32_t crc32_compute(const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }
    return ~crc;
}

static void write_gpt_structures(FILE* img, uint32_t total_sectors, uint32_t part_start, uint32_t part_sectors) {
    // 1. Protective MBR (LBA 0)
    ProtectiveMBR pmbr;
    memset(&pmbr, 0, sizeof(pmbr));
    pmbr.parts[0].os_type   = 0xEE;
    pmbr.parts[0].start_chs[0] = 0x00;
    pmbr.parts[0].start_chs[1] = 0x02;
    pmbr.parts[0].start_chs[2] = 0x00;
    pmbr.parts[0].end_chs[0]   = 0xFF;
    pmbr.parts[0].end_chs[1]   = 0xFF;
    pmbr.parts[0].end_chs[2]   = 0xFF;
    pmbr.parts[0].start_lba = 1;
    pmbr.parts[0].size_lba  = total_sectors - 1;
    pmbr.signature          = 0xAA55;
    fseek(img, 0, SEEK_SET);
    fwrite(&pmbr, 1, 512, img);

    // 2. Partition Entry Array (128 записей по 128 байт = 32 сектора)
    GPT_PartEntry entries[128];
    memset(entries, 0, sizeof(entries));

    // EFI System Partition GUID: C12A7328-F81F-11D2-BA4B-00A0C93EC93B
    const uint8_t esp_guid[16] = {
        0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
        0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B
    };
    const uint8_t part_guid[16] = {
        0x41, 0x4B, 0x52, 0x59, 0x4C, 0x4F, 0x53, 0x20,
        0x55, 0x45, 0x46, 0x49, 0x30, 0x36, 0x44, 0x01
    };
    memcpy(entries[0].type_guid, esp_guid, 16);
    memcpy(entries[0].unique_guid, part_guid, 16);
    entries[0].start_lba = part_start;
    entries[0].end_lba   = part_start + part_sectors - 1;

    const char* label = "AKRYLOS EFI";
    for (int i = 0; label[i]; i++) entries[0].name[i] = (uint16_t)label[i];

    uint32_t entries_crc = crc32_compute(entries, sizeof(entries));

    // 3. Primary GPT Header (LBA 1) и Partition Entries (LBA 2..33)
    GPT_Header hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.signature, "EFI PART", 8);
    hdr.revision           = 0x00010000;
    hdr.header_size        = 92;
    hdr.my_lba             = 1;
    hdr.alternate_lba      = total_sectors - 1;
    hdr.first_usable_lba   = 34;
    hdr.last_usable_lba    = total_sectors - 34;
    memcpy(hdr.disk_guid, part_guid, 16);
    hdr.disk_guid[15]      = 0x02;
    hdr.part_entry_lba     = 2;
    hdr.num_part_entries   = 128;
    hdr.size_of_part_entry = 128;
    hdr.part_entry_crc32   = entries_crc;
    hdr.header_crc32       = crc32_compute(&hdr, 92);

    fseek(img, 512, SEEK_SET);
    fwrite(&hdr, 1, 512, img);
    fwrite(entries, 1, sizeof(entries), img);

    // 4. Backup GPT Entries и Backup GPT Header в самом конце образа
    uint64_t backup_entries_lba = total_sectors - 33;
    fseek(img, (long)(backup_entries_lba * 512), SEEK_SET);
    fwrite(entries, 1, sizeof(entries), img);

    hdr.my_lba         = total_sectors - 1;
    hdr.alternate_lba  = 1;
    hdr.part_entry_lba = backup_entries_lba;
    hdr.header_crc32   = 0;
    hdr.header_crc32   = crc32_compute(&hdr, 92);
    fwrite(&hdr, 1, 512, img);
}

static void set_fat_cluster(FILE* img, uint32_t fat_offset, uint32_t fat_bytes, uint32_t cluster, uint32_t val) {
    fseek(img, fat_offset + cluster * 4, SEEK_SET);
    fwrite(&val, 4, 1, img);
    fseek(img, fat_offset + fat_bytes + cluster * 4, SEEK_SET);
    fwrite(&val, 4, 1, img);
}

static uint32_t create_dir_fat32(FILE* img, uint32_t parent_cluster, const char* dir_name,
                                 uint32_t* next_cluster, uint32_t fat_offset, uint32_t fat_bytes,
                                 uint32_t data_offset, uint32_t* parent_entry_idx) {
    uint32_t dir_cluster = (*next_cluster)++;
    set_fat_cluster(img, fat_offset, fat_bytes, dir_cluster, 0x0FFFFFFF);

    uint8_t dir_sec[512] = {0};
    FAT32_DirEntry* dot = (FAT32_DirEntry*)dir_sec;
    memcpy(dot[0].name, ".          ", 11);
    dot[0].attr        = 0x10;
    dot[0].fst_clus_hi = (uint16_t)(dir_cluster >> 16);
    dot[0].fst_clus_lo = (uint16_t)(dir_cluster & 0xFFFF);

    uint32_t up_clus = (parent_cluster == 2) ? 0 : parent_cluster;
    memcpy(dot[1].name, "..         ", 11);
    dot[1].attr        = 0x10;
    dot[1].fst_clus_hi = (uint16_t)(up_clus >> 16);
    dot[1].fst_clus_lo = (uint16_t)(up_clus & 0xFFFF);

    fseek(img, data_offset + (dir_cluster - 2) * 512, SEEK_SET);
    fwrite(dir_sec, 1, 512, img);

    FAT32_DirEntry entry;
    memset(&entry, 0, sizeof(FAT32_DirEntry));
    memcpy(entry.name, dir_name, 11);
    entry.attr        = 0x10;
    entry.fst_clus_hi = (uint16_t)(dir_cluster >> 16);
    entry.fst_clus_lo = (uint16_t)(dir_cluster & 0xFFFF);

    uint32_t offset = data_offset + (parent_cluster - 2) * 512 + (*parent_entry_idx) * sizeof(FAT32_DirEntry);
    fseek(img, offset, SEEK_SET);
    fwrite(&entry, sizeof(FAT32_DirEntry), 1, img);
    (*parent_entry_idx)++;

    return dir_cluster;
}

static int add_file_to_dir(FILE* img, uint32_t dir_cluster, const char* src_path, const char* fat_name,
                           uint32_t* next_cluster, uint32_t fat_offset, uint32_t fat_bytes,
                           uint32_t data_offset, uint32_t* dir_entry_idx) {
    FILE* f = fopen(src_path, "rb");
    if (!f) return 0;

    fseek(f, 0, SEEK_END);
    uint32_t size = (uint32_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size == 0) { fclose(f); return 0; }

    uint8_t* buffer = (uint8_t*)malloc(size);
    fread(buffer, 1, size, f);
    fclose(f);

    uint32_t start_cluster   = *next_cluster;
    uint32_t clusters_needed = (size + 511) / 512;

    fseek(img, data_offset + (start_cluster - 2) * 512, SEEK_SET);
    fwrite(buffer, 1, size, img);
    free(buffer);

    for (uint32_t i = 0; i < clusters_needed; i++) {
        uint32_t current  = start_cluster + i;
        uint32_t next_val = (i == clusters_needed - 1) ? 0x0FFFFFFF : (current + 1);
        set_fat_cluster(img, fat_offset, fat_bytes, current, next_val);
    }
    *next_cluster += clusters_needed;

    FAT32_DirEntry entry;
    memset(&entry, 0, sizeof(FAT32_DirEntry));
    memcpy(entry.name, fat_name, 11);
    entry.attr        = 0x20;
    entry.fst_clus_hi = (uint16_t)(start_cluster >> 16);
    entry.fst_clus_lo = (uint16_t)(start_cluster & 0xFFFF);
    entry.file_size   = size;

    uint32_t offset = data_offset + (dir_cluster - 2) * 512 + (*dir_entry_idx) * sizeof(FAT32_DirEntry);
    fseek(img, offset, SEEK_SET);
    fwrite(&entry, sizeof(FAT32_DirEntry), 1, img);
    (*dir_entry_idx)++;

    return 1;
}

int main(void) {
    const uint32_t TOTAL_SECTORS    = 65536; // 32 MB
    const uint32_t PART_START       = 2048;  // LBA 2048 (выравнивание 1 МБ)
    const uint32_t PART_SECTORS     = TOTAL_SECTORS - PART_START - 64;
    const uint32_t RESERVED_SECTORS = 32;
    const uint32_t FAT_SIZE_SECTORS = 512;

    FILE* img = fopen("build/AkrylOS_UEFI.img", "wb+");
    if (!img) return 1;

    uint8_t zero[512] = {0};
    for (uint32_t i = 0; i < TOTAL_SECTORS; i++) fwrite(zero, 1, 512, img);

    write_gpt_structures(img, TOTAL_SECTORS, PART_START, PART_SECTORS);

    // Инициализация FAT32 VBR на EFI System Partition
    FAT32_VBR vbr;
    memset(&vbr, 0, sizeof(vbr));
    vbr.jmp[0]        = 0xEB; vbr.jmp[1] = 0x58; vbr.jmp[2] = 0x90;
    memcpy(vbr.oem, "MSWIN4.1", 8);
    vbr.bytes_per_sec = 512;
    vbr.sec_per_clus  = 1;
    vbr.rsvd_sec_cnt  = RESERVED_SECTORS;
    vbr.num_fats      = 2;
    vbr.media         = 0xF8;
    vbr.sec_per_trk   = 63;
    vbr.num_heads     = 255;
    vbr.hidd_sec      = PART_START;
    vbr.tot_sec32     = PART_SECTORS;
    vbr.fat_sz32      = FAT_SIZE_SECTORS;
    vbr.root_clus     = 2;
    vbr.fs_info       = 1;
    vbr.bk_boot_sec   = 6;
    vbr.drv_num       = 0x80;
    vbr.boot_sig      = 0x29;
    vbr.vol_id        = 0x06D02026;
    memcpy(vbr.vol_lab,      "AKRYLOS EFI", 11);
    memcpy(vbr.fil_sys_type, "FAT32   ",     8);
    vbr.trail_sig     = 0xAA55;

    uint32_t part_byte_offset = PART_START * 512;
    fseek(img, part_byte_offset, SEEK_SET);
    fwrite(&vbr, 1, 512, img);

    // Сектор FSInfo (LBA PART_START + 1)
    uint8_t fsinfo[512] = {0};
    *(uint32_t*)(fsinfo + 0)   = 0x41615252;
    *(uint32_t*)(fsinfo + 484) = 0x61417272;
    *(uint32_t*)(fsinfo + 488) = 0xFFFFFFFF;
    *(uint32_t*)(fsinfo + 492) = 0xFFFFFFFF;
    *(uint16_t*)(fsinfo + 510) = 0xAA55;
    fseek(img, part_byte_offset + 512, SEEK_SET);
    fwrite(fsinfo, 1, 512, img);

    uint32_t fat_offset  = part_byte_offset + (RESERVED_SECTORS * 512);
    uint32_t fat_bytes   = FAT_SIZE_SECTORS * 512;
    uint32_t fat_init[3] = { 0x0FFFFFF8, 0x0FFFFFFF, 0x0FFFFFFF };
    fseek(img, fat_offset, SEEK_SET);
    fwrite(fat_init, 4, 3, img);
    fseek(img, fat_offset + fat_bytes, SEEK_SET);
    fwrite(fat_init, 4, 3, img);

    uint32_t data_offset = part_byte_offset + ((RESERVED_SECTORS + 2 * FAT_SIZE_SECTORS) * 512);

    // Метка тома в первой записи корневого каталога (кластер 2)
    uint8_t root_sec[512] = {0};
    FAT32_DirEntry* vol = (FAT32_DirEntry*)root_sec;
    memcpy(vol[0].name, "AKRYLOS EFI", 11);
    vol[0].attr = 0x08;
    fseek(img, data_offset, SEEK_SET);
    fwrite(root_sec, 1, 512, img);

    uint32_t next_cluster = 3;
    uint32_t root_idx     = 1;


    // 1. Стандартный загрузочный путь UEFI: \EFI\BOOT\BOOTIA32.EFI и \EFI\BOOT\BOOTX64.EFI
    uint32_t efi_clus  = create_dir_fat32(img, 2, "EFI        ", &next_cluster, fat_offset, fat_bytes, data_offset, &root_idx);
    uint32_t efi_idx   = 2;
    uint32_t boot_clus = create_dir_fat32(img, efi_clus, "BOOT       ", &next_cluster, fat_offset, fat_bytes, data_offset, &efi_idx);
    uint32_t boot_idx  = 2;

    add_file_to_dir(img, boot_clus, "build/BOOTIA32.EFI", "BOOTIA32EFI", &next_cluster, fat_offset, fat_bytes, data_offset, &boot_idx);

    // 2. Ядро, системные библиотеки и оболочка: \AKRYLOS
    uint32_t akrylos_clus = create_dir_fat32(img, 2, "AKRYLOS    ", &next_cluster, fat_offset, fat_bytes, data_offset, &root_idx);
    uint32_t akrylos_idx  = 2;

    add_file_to_dir(img, akrylos_clus, "build/akrylos.krn",  "AKRYLOS KRN", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/hal.lba",      "HAL     LBA", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/akrnlib.lba",  "AKRNLIB LBA", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/bootdisp.lba", "BOOTDISPLBA", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/sesmgr.krn",   "SESMGR  KRN", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/shell.prg",    "SHELL   PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/matrix.prg",   "MATRIX  PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/ai.prg",       "AI      PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/spktest.prg",  "SPKTEST PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/aiesrv.prg",   "AIESRV  PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/aielib.lba",   "AIELIB  LBA", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/command.prg",  "COMMAND PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/calc.prg",     "CALC    PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);

    // 3. Драйверы: \AKRYLOS\DRIVERS
    uint32_t drv_clus = create_dir_fat32(img, akrylos_clus, "DRIVERS    ", &next_cluster, fat_offset, fat_bytes, data_offset, &akrylos_idx);
    uint32_t drv_idx  = 2;

    add_file_to_dir(img, drv_clus, "build/ata.adr",      "ATA     ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/keyboard.adr", "KEYBOARDADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/fat32.adr",    "FAT32   ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/time.adr",     "TIME    ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/cpuid.adr",    "CPUID   ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/pci.adr",      "PCI     ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/acpi.adr",     "ACPI    ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/sata.adr",     "SATA    ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/ramdisk.adr",  "RAMDISK ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/speaker.adr",  "SPEAKER ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/simpdisp.adr", "SIMPDISPADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/usb_ehci.adr", "USB_EHCIADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/mouse.adr",    "MOUSE   ADR", &next_cluster, fat_offset, fat_bytes, data_offset, &drv_idx);

    // 4. Программы и пользовательские каталоги: \PROGRAMS и \USERS
    uint32_t prog_clus = create_dir_fat32(img, 2, "PROGRAMS   ", &next_cluster, fat_offset, fat_bytes, data_offset, &root_idx);
    uint32_t prog_idx  = 2;

    add_file_to_dir(img, prog_clus, "build/snake.prg",    "SNAKE   PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &prog_idx);
    add_file_to_dir(img, prog_clus, "build/startgui.prg", "STARTGUIPRG", &next_cluster, fat_offset, fat_bytes, data_offset, &prog_idx);
    add_file_to_dir(img, prog_clus, "build/hello.prg",    "HELLO   PRG", &next_cluster, fat_offset, fat_bytes, data_offset, &prog_idx);

    create_dir_fat32(img, 2, "USERS      ", &next_cluster, fat_offset, fat_bytes, data_offset, &root_idx);

    fclose(img);
    return 0;
}
