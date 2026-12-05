#include "fat32.h"
#include "../Akrylkernel/systable.h"

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint32_t entry_offset;
    uint32_t image_size;
    uint8_t  type;
    uint8_t  reserved[3];
} AkrylHeader;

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
#pragma pack(pop)

#define AKRN_MAGIC        0x4E524B41
#define SAFE_MEMORY_LIMIT 0x00088000

typedef struct {
    uint8_t  active;
    uint8_t  ata_drive;
    uint32_t fat_start;
    uint32_t data_start;
} LogicalDrive;

static LogicalDrive drives[26];
static int current_drive = 2;

static char to_upper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int mem_eq(const void* s1, const void* s2, uint32_t n) {
    const uint8_t* p1 = (const uint8_t*)s1;
    const uint8_t* p2 = (const uint8_t*)s2;
    for (uint32_t i = 0; i < n; i++) {
        if (p1[i] != p2[i]) return 0;
    }
    return 1;
}

// =========================================================================
// 1. ÀÂÒÎÎÏÐÅÄÅËÅÍÈÅ ÐÀÇÄÅËÎÂ FAT32 ÍÀ ÊÀÍÀËÀÕ IDE (0..3)
// =========================================================================
static int probe_ata_fat32(uint8_t ata_id, LogicalDrive* out_drv) {
    if (SYS_TABLE->ata_identify && !SYS_TABLE->ata_identify(ata_id)) return 0;

    uint8_t sec[512];
    if (!SYS_TABLE->ata_read_sector(ata_id, 0, sec)) return 0;
    if (sec[510] != 0x55 || sec[511] != 0xAA) return 0;

    uint32_t part_lba = 0;
    if (!mem_eq(sec + 0x52, "FAT32   ", 8)) {
        for (int p = 0; p < 4; p++) {
            uint8_t* entry = sec + 0x1BE + p * 16;
            uint8_t ptype = entry[4];
            if (ptype == 0x0B || ptype == 0x0C) {
                part_lba = *(uint32_t*)(entry + 8);
                break;
            }
        }
        if (part_lba == 0) return 0;
        if (!SYS_TABLE->ata_read_sector(ata_id, part_lba, sec)) return 0;
        if (sec[510] != 0x55 || sec[511] != 0xAA) return 0;
        if (!mem_eq(sec + 0x52, "FAT32   ", 8)) return 0;
    }

    uint16_t reserved_sec = *(uint16_t*)(sec + 14);
    uint8_t  fat_count    = sec[16];
    uint32_t fat_size_32  = *(uint32_t*)(sec + 36);

    if (reserved_sec == 0 || fat_count == 0 || fat_size_32 == 0) return 0;

    out_drv->active     = 1;
    out_drv->ata_drive  = ata_id;
    out_drv->fat_start  = part_lba + reserved_sec;
    out_drv->data_start = out_drv->fat_start + (uint32_t)fat_count * fat_size_32;
    return 1;
}

void fs_init(uint32_t drive_num, uint32_t fat_start, uint32_t data_start) {
    for (int i = 0; i < 26; i++) drives[i].active = 0;

    // Çàãðóçî÷íûé äèñê âñåãäà ìîíòèðóåòñÿ êàê C:
    drives[2].active     = 1;
    drives[2].ata_drive  = 0;
    drives[2].fat_start  = fat_start;
    drives[2].data_start = data_start;
    current_drive = 2;

    int next_letter = 3; // 'D'
    for (uint8_t ata_id = 1; ata_id < 4; ata_id++) {
        if (probe_ata_fat32(ata_id, &drives[next_letter])) {
            next_letter++;
        }
    }
}

char fs_get_current_drive(void) {
    if (current_drive < 0 || current_drive > 25 || !drives[current_drive].active) {
        current_drive = 2;
    }
    return (char)('A' + current_drive);
}

int fs_set_current_drive(char letter) {
    char up = to_upper(letter);
    if (up >= 'A' && up <= 'Z' && drives[up - 'A'].active) {
        current_drive = up - 'A';
        return 1;
    }
    return 0;
}

uint32_t fs_get_drives_mask(void) {
    uint32_t mask = 0;
    for (int i = 0; i < 26; i++) {
        if (drives[i].active) mask |= (1U << i);
    }
    return mask;
}

// =========================================================================
// 2. ÐÀÇÁÎÐ ÈÌ¨Í 8.3 È ÍÀÂÈÃÀÖÈß ÏÎ ÊËÀÑÒÅÐÀÌ FAT32
// =========================================================================
static const char* next_path_segment(const char* p, char* out_fat_name) {
    while (*p == '\\' || *p == '/') p++;
    if (*p == '\0') return 0;

    for (int i = 0; i < 11; i++) out_fat_name[i] = ' ';

    if (p[0] == '.' && (p[1] == '\0' || p[1] == '\\' || p[1] == '/')) {
        out_fat_name[0] = '.';
        return p + 1;
    }
    if (p[0] == '.' && p[1] == '.' && (p[2] == '\0' || p[2] == '\\' || p[2] == '/')) {
        out_fat_name[0] = '.';
        out_fat_name[1] = '.';
        return p + 2;
    }

    int idx = 0;
    while (*p && *p != '\\' && *p != '/' && *p != '.' && idx < 8) {
        out_fat_name[idx++] = to_upper(*p++);
    }
    while (*p && *p != '\\' && *p != '/' && *p != '.') p++;

    if (*p == '.') {
        p++;
        idx = 8;
        while (*p && *p != '\\' && *p != '/' && idx < 11) {
            out_fat_name[idx++] = to_upper(*p++);
        }
        while (*p && *p != '\\' && *p != '/') p++;
    }
    return p;
}

static uint32_t get_next_cluster_cached(LogicalDrive* d, uint32_t cluster, uint8_t* fat_buf, uint32_t* cached_sec) {
    uint32_t fat_sec = d->fat_start + (cluster * 4) / 512;
    uint32_t fat_off = (cluster * 4) % 512;

    if (*cached_sec != fat_sec) {
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) return 0x0FFFFFFF;
        *cached_sec = fat_sec;
    }
    return (*(uint32_t*)(fat_buf + fat_off)) & 0x0FFFFFFF;
}

static int find_in_dir(LogicalDrive* d, uint32_t dir_cluster, const char* fat_name, FAT32_DirEntry* out_entry) {
    uint8_t sec_buf[512];
    uint8_t fat_buf[512];
    uint32_t cached_fat_sec = 0xFFFFFFFF;
    uint32_t cluster = dir_cluster;

    while (cluster >= 2 && cluster < 0x0FFFFFF8) {
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (cluster - 2), sec_buf)) return 0;

        FAT32_DirEntry* entries = (FAT32_DirEntry*)sec_buf;
        for (int i = 0; i < 16; i++) {
            if (entries[i].name[0] == 0x00) return 0;
            if ((uint8_t)entries[i].name[0] == 0xE5 || (entries[i].attr & 0x08)) continue;

            if (mem_eq(entries[i].name, fat_name, 11)) {
                *out_entry = entries[i];
                return 1;
            }
        }
        cluster = get_next_cluster_cached(d, cluster, fat_buf, &cached_fat_sec);
    }
    return 0;
}

static int resolve_dir_cluster(const char* dir_path, LogicalDrive** out_d, uint32_t* out_clus) {
    int drv = current_drive;
    const char* p = dir_path;

    if (p[0] != '\0' && p[1] == ':') {
        char letter = to_upper(p[0]);
        if (letter < 'A' || letter > 'Z') return 0;
        drv = letter - 'A';
        p += 2;
    }
    if (!drives[drv].active) return 0;

    LogicalDrive* d = &drives[drv];
    uint32_t cur_cluster = 2;
    char fat_name[11];
    FAT32_DirEntry entry;

    while ((p = next_path_segment(p, fat_name)) != 0) {
        if (!find_in_dir(d, cur_cluster, fat_name, &entry)) return 0;
        if (!(entry.attr & 0x10)) return 0;
        cur_cluster = ((uint32_t)entry.fst_clus_hi << 16) | entry.fst_clus_lo;
        if (cur_cluster == 0) cur_cluster = 2;
    }

    *out_d = d;
    *out_clus = cur_cluster;
    return 1;
}

// =========================================================================
// 3. ÏÅÐÅ×ÈÑËÅÍÈÅ ÊÀÒÀËÎÃÀ È ÁÅÇÎÏÀÑÍÀß ÇÀÃÐÓÇÊÀ ÌÎÄÓËÅÉ
// =========================================================================
int fs_list_entry(const char* dir_path, uint32_t index, char* out_name13, uint8_t* out_attr, uint32_t* out_size) {
    if (!SYS_TABLE->ata_read_sector) return 0;

    LogicalDrive* d = 0;
    uint32_t cluster = 2;
    if (!resolve_dir_cluster(dir_path, &d, &cluster)) return 0;

    if (index == 0xFFFFFFFF) return 1;

    uint8_t sec_buf[512];
    uint8_t fat_buf[512];
    uint32_t cached_fat_sec = 0xFFFFFFFF;
    uint32_t cur_idx = 0;

    while (cluster >= 2 && cluster < 0x0FFFFFF8) {
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (cluster - 2), sec_buf)) return 0;

        FAT32_DirEntry* entries = (FAT32_DirEntry*)sec_buf;
        for (int i = 0; i < 16; i++) {
            if (entries[i].name[0] == 0x00) return 0;
            if ((uint8_t)entries[i].name[0] == 0xE5 || (entries[i].attr & 0x08)) continue;

            if (cur_idx == index) {
                int pos = 0;
                for (int j = 0; j < 8 && entries[i].name[j] != ' '; j++) out_name13[pos++] = entries[i].name[j];
                if (entries[i].name[8] != ' ') {
                    out_name13[pos++] = '.';
                    for (int j = 8; j < 11 && entries[i].name[j] != ' '; j++) out_name13[pos++] = entries[i].name[j];
                }
                out_name13[pos] = '\0';
                *out_attr = entries[i].attr;
                *out_size = entries[i].file_size;
                return 1;
            }
            cur_idx++;
        }
        cluster = get_next_cluster_cached(d, cluster, fat_buf, &cached_fat_sec);
    }
    return 0;
}

uint32_t fs_load_exec(const char* path, uint32_t load_addr) {
    if (!SYS_TABLE->ata_read_sector || load_addr == 0) return 0;

    volatile uint32_t* hdr_magic_ptr = (volatile uint32_t*)load_addr;
    *hdr_magic_ptr = 0;

    int drv = current_drive;
    const char* p = path;

    if (p[0] != '\0' && p[1] == ':') {
        char letter = to_upper(p[0]);
        if (letter < 'A' || letter > 'Z') return 0;
        drv = letter - 'A';
        p += 2;
    }
    if (!drives[drv].active) return 0;

    LogicalDrive* d = &drives[drv];
    uint32_t cur_cluster = 2;
    char fat_name[11];
    FAT32_DirEntry entry;

    while ((p = next_path_segment(p, fat_name)) != 0) {
        if (!find_in_dir(d, cur_cluster, fat_name, &entry)) return 0;
        cur_cluster = ((uint32_t)entry.fst_clus_hi << 16) | entry.fst_clus_lo;
        if (cur_cluster == 0) cur_cluster = 2;

        if (*p == '\0') {
            if (entry.attr & 0x10) return 0;
            if (entry.file_size < sizeof(AkrylHeader)) return 0;
            if (load_addr + entry.file_size >= SAFE_MEMORY_LIMIT) return 0;

            uint8_t* dest = (uint8_t*)load_addr;
            uint8_t fat_buf[512];
            uint32_t cached_fat_sec = 0xFFFFFFFF;
            uint32_t fclus = cur_cluster;
            uint32_t loaded_bytes = 0;

            while (fclus >= 2 && fclus < 0x0FFFFFF8) {
                if ((uint32_t)dest + 512 >= SAFE_MEMORY_LIMIT) {
                    *hdr_magic_ptr = 0;
                    return 0;
                }
                if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (fclus - 2), dest)) {
                    *hdr_magic_ptr = 0;
                    return 0;
                }
                dest += 512;
                loaded_bytes += 512;
                fclus = get_next_cluster_cached(d, fclus, fat_buf, &cached_fat_sec);
            }

            if (loaded_bytes < entry.file_size) {
                *hdr_magic_ptr = 0;
                return 0;
            }

            AkrylHeader* hdr = (AkrylHeader*)load_addr;
            if (hdr->magic != AKRN_MAGIC) {
                *hdr_magic_ptr = 0;
                return 0;
            }
            return load_addr + hdr->entry_offset;
        }
    }
    return 0;
}

int driver_main(void) {
    SYS_TABLE->fs_init            = fs_init;
    SYS_TABLE->fs_load_exec       = fs_load_exec;
    SYS_TABLE->fs_get_drive       = fs_get_current_drive;
    SYS_TABLE->fs_set_drive       = fs_set_current_drive;
    SYS_TABLE->fs_get_drives_mask = fs_get_drives_mask;
    SYS_TABLE->fs_list_entry      = fs_list_entry;
    return 1;
}
