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
#define SAFE_MEMORY_LIMIT 0xFFFFFFFF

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

static int probe_ata_fat32(uint8_t ata_id, LogicalDrive* out_drv) {
    if (SYS_TABLE->ata_identify && !SYS_TABLE->ata_identify(ata_id)) return 0;

    uint8_t sec[512];
    if (!SYS_TABLE->ata_read_sector(ata_id, 0, sec)) return 0;
    if (sec[510] != 0x55 || sec[511] != 0xAA) return 0;

    uint32_t part_lba = 0;
    uint16_t test_res = *(uint16_t*)(sec + 14);
    uint8_t  test_fc  = sec[16];
    uint32_t test_fsz = *(uint32_t*)(sec + 36);

    // If LBA 0 is not a valid FAT32 VBR, look for the FAT32 partition in the MBR partition table
    if (test_res == 0 || test_fc == 0 || test_fsz == 0) {
        for (int p = 0; p < 4; p++) {
            uint8_t* entry = sec + 0x1BE + p * 16;
            if (entry[4] == 0x0B || entry[4] == 0x0C) {
                part_lba = *(uint32_t*)(entry + 8);
                break;
            }
        }
        if (part_lba == 0) return 0;
        if (!SYS_TABLE->ata_read_sector(ata_id, part_lba, sec)) return 0;
        if (sec[510] != 0x55 || sec[511] != 0xAA) return 0;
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
    (void)drive_num;
    if (fat_start != 0 && data_start != 0) {
        drives[2].active     = 1;
        drives[2].ata_drive  = 0;
        drives[2].fat_start  = fat_start;
        drives[2].data_start = data_start;
    } else {
        probe_ata_fat32(0, &drives[2]);
    }
    current_drive = 2;

    int next_letter = 3;
    for (uint8_t ata_id = 1; ata_id < 4; ata_id++) {
        if (probe_ata_fat32(ata_id, &drives[next_letter])) next_letter++;
    }
}

char fs_get_current_drive(void) {
    if (current_drive < 0 || current_drive > 25 || !drives[current_drive].active) current_drive = 2;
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
    for (int i = 0; i < 26; i++) if (drives[i].active) mask |= (1U << i);
    return mask;
}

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
    while (*p && *p != '\\' && *p != '/' && *p != '.' && idx < 8) out_fat_name[idx++] = to_upper(*p++);
    while (*p && *p != '\\' && *p != '/' && *p != '.') p++;

    if (*p == '.') {
        p++;
        idx = 8;
        while (*p && *p != '\\' && *p != '/' && idx < 11) out_fat_name[idx++] = to_upper(*p++);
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
    uint8_t sec_buf[512], fat_buf[512];
    uint32_t cached_fat_sec = 0xFFFFFFFF, cluster = dir_cluster;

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

static int resolve_parent_dir(const char* path, LogicalDrive** out_d, uint32_t* out_parent_clus, char* out_leaf_name) {
    int drv = current_drive;
    const char* p = path;
    if (p[0] != '\0' && p[1] == ':') {
        char up = to_upper(p[0]);
        if (up < 'A' || up > 'Z' || !drives[up - 'A'].active) return 0;
        drv = up - 'A';
        p += 2;
    }
    LogicalDrive* d = &drives[drv];
    uint32_t cur = 2;
    FAT32_DirEntry ent;

    while (1) {
        const char* next = next_path_segment(p, out_leaf_name);
        if (!next) return 0;
        if (*next == '\0') break;
        if (!find_in_dir(d, cur, out_leaf_name, &ent) || !(ent.attr & 0x10)) return 0;
        cur = ((uint32_t)ent.fst_clus_hi << 16) | ent.fst_clus_lo;
        if (cur == 0) cur = 2;
        p = next;
    }
    *out_d = d;
    *out_parent_clus = cur;
    return 1;
}

static uint32_t alloc_free_cluster(LogicalDrive* d) {
    uint8_t fat_buf[512];
    uint32_t max_sec = (d->data_start > d->fat_start) ? (d->data_start - d->fat_start) : 1024;
    for (uint32_t sec = 0; sec < max_sec; sec++) {
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->fat_start + sec, fat_buf)) return 0;
        uint32_t* entries = (uint32_t*)fat_buf;
        for (int i = 0; i < 128; i++) {
            uint32_t clus = sec * 128 + (uint32_t)i;
            if (clus < 3) continue;
            if ((entries[i] & 0x0FFFFFFF) == 0) {
                entries[i] = 0x0FFFFFFF;
                if (!SYS_TABLE->ata_write_sector(d->ata_drive, d->fat_start + sec, fat_buf)) return 0;
                uint8_t zero[512];
                for (int z = 0; z < 512; z++) zero[z] = 0;
                SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (clus - 2), zero);
                return clus;
            }
        }
    }
    return 0;
}

static int add_dir_entry(LogicalDrive* d, uint32_t dir_clus, const char* fat_name, uint8_t attr, uint32_t first_clus, uint32_t size) {
    uint8_t sec_buf[512];
    if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (dir_clus - 2), sec_buf)) return 0;

    FAT32_DirEntry* ent = (FAT32_DirEntry*)sec_buf;
    for (int i = 0; i < 16; i++) {
        if (ent[i].name[0] == 0x00 || (uint8_t)ent[i].name[0] == 0xE5) {
            for (int k = 0; k < 11; k++) ent[i].name[k] = fat_name[k];
            ent[i].attr        = attr;
            ent[i].nt_res      = 0;
            ent[i].fst_clus_hi = (uint16_t)(first_clus >> 16);
            ent[i].fst_clus_lo = (uint16_t)(first_clus & 0xFFFF);
            ent[i].file_size   = size;
            return SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (dir_clus - 2), sec_buf);
        }
    }
    return 0;
}

int fs_mkdir(const char* path) {
    if (!SYS_TABLE->ata_write_sector) return 0;
    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char fat_name[11];
    FAT32_DirEntry existing;

    if (!resolve_parent_dir(path, &d, &parent_clus, fat_name)) return 0;
    if (find_in_dir(d, parent_clus, fat_name, &existing)) return 0;

    uint32_t new_clus = alloc_free_cluster(d);
    if (!new_clus) return 0;

    // Clear the new folder's cluster with zeros so that no garbage remains in slots 2..15
    uint8_t zero_buf[512];
    for (int i = 0; i < 512; i++) zero_buf[i] = 0;
    if (!SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (new_clus - 2), zero_buf)) return 0;

    add_dir_entry(d, new_clus, ".          ", 0x10, new_clus, 0);
    add_dir_entry(d, new_clus, "..         ", 0x10, (parent_clus == 2) ? 0 : parent_clus, 0);
    return add_dir_entry(d, parent_clus, fat_name, 0x10, new_clus, 0);
}


static uint32_t fat_alloc_cluster(LogicalDrive* d) {
    uint8_t fat_buf[512];
    // Scan the first 128 sectors of the FAT table (up to 16,384 clusters)
    for (uint32_t s = 0; s < 128; s++) {
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->fat_start + s, fat_buf)) return 0;
        uint32_t* entries = (uint32_t*)fat_buf;
        for (uint32_t i = 0; i < 128; i++) {
            uint32_t clus = s * 128 + i;
            if (clus < 2) continue;
            if ((entries[i] & 0x0FFFFFFF) == 0) {
                entries[i] = (entries[i] & 0xF0000000) | 0x0FFFFFFF; // Конец цепочки
                if (!SYS_TABLE->ata_write_sector(d->ata_drive, d->fat_start + s, fat_buf)) return 0;
                return clus;
            }
        }
    }
    return 0;
}

static int fat_link_cluster(LogicalDrive* d, uint32_t prev_clus, uint32_t next_clus) {
    uint32_t fat_sec = d->fat_start + (prev_clus * 4) / 512;
    uint32_t fat_off = (prev_clus * 4) % 512;
    uint8_t fat_buf[512];

    if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) return 0;
    uint32_t* entry = (uint32_t*)(fat_buf + fat_off);
    *entry = (*entry & 0xF0000000) | (next_clus & 0x0FFFFFFF);
    return SYS_TABLE->ata_write_sector(d->ata_drive, fat_sec, fat_buf);
}

static void fat_set_next_cluster(LogicalDrive* d, uint32_t clus, uint32_t next_clus) {
    uint32_t fat_sec = d->fat_start + (clus * 4) / 512;
    uint32_t fat_off = (clus * 4) % 512;
    uint8_t fat_buf[512];

    if (SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) {
        uint32_t* entry = (uint32_t*)(fat_buf + fat_off);
        *entry = (*entry & 0xF0000000) | (next_clus & 0x0FFFFFFF);
        SYS_TABLE->ata_write_sector(d->ata_drive, fat_sec, fat_buf);
    }
}

static void fat_free_chain(LogicalDrive* d, uint32_t start_clus) {
    uint32_t clus = start_clus;
    while (clus >= 2 && clus < 0x0FFFFFF8) {
        uint32_t fat_sec = d->fat_start + (clus * 4) / 512;
        uint32_t fat_off = (clus * 4) % 512;
        uint8_t fat_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) break;

        uint32_t next_clus = (*(uint32_t*)(fat_buf + fat_off)) & 0x0FFFFFFF;
        *(uint32_t*)(fat_buf + fat_off) &= 0xF0000000;
        SYS_TABLE->ata_write_sector(d->ata_drive, fat_sec, fat_buf);
        clus = next_clus;
    }
}

int fs_write_file(const char* path, const uint8_t* data, uint32_t size) {
    if (!SYS_TABLE->ata_write_sector) return 0;
    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char fat_name[11];
    FAT32_DirEntry existing;

    if (!resolve_parent_dir(path, &d, &parent_clus, fat_name)) return 0;

    uint32_t first_clus = 0;
    if (size > 0) {
        first_clus = alloc_free_cluster(d);
        if (!first_clus) return 0;
    }

    if (find_in_dir(d, parent_clus, fat_name, &existing)) {
        if (existing.attr & 0x10) {
            if (first_clus) fat_free_chain(d, first_clus);
            return 0;
        }
        uint32_t old_clus = ((uint32_t)existing.fst_clus_hi << 16) | existing.fst_clus_lo;
        if (old_clus >= 2) fat_free_chain(d, old_clus);

        uint8_t sec_buf[512];
        SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (parent_clus - 2), sec_buf);
        FAT32_DirEntry* ent = (FAT32_DirEntry*)sec_buf;
        for (int i = 0; i < 16; i++) {
            if (mem_eq(ent[i].name, fat_name, 11)) {
                ent[i].fst_clus_hi = (uint16_t)(first_clus >> 16);
                ent[i].fst_clus_lo = (uint16_t)(first_clus & 0xFFFF);
                ent[i].file_size   = size;
                break;
            }
        }
        SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (parent_clus - 2), sec_buf);
    } else {
        if (!add_dir_entry(d, parent_clus, fat_name, 0x20, first_clus, size)) {
            if (first_clus) fat_free_chain(d, first_clus);
            return 0;
        }
    }

    if (size == 0) return 1;

    // Multi-cluster recording (1 sector per cluster, with extension to spc if available)
    uint32_t spc = 1;
    uint32_t curr_clus = first_clus;
    uint32_t written = 0;
    uint8_t sector[512];

    while (written < size) {
        uint32_t clus_lba = d->data_start + (curr_clus - 2) * spc;

        for (uint32_t s = 0; s < spc && written < size; s++) {
            for (uint32_t i = 0; i < 512; i++) {
                sector[i] = (written + i < size) ? data[written + i] : 0;
            }
            if (!SYS_TABLE->ata_write_sector(d->ata_drive, clus_lba + s, sector)) return 0;
            written += 512;
        }

        if (written < size) {
            uint32_t next_clus = alloc_free_cluster(d);
            if (!next_clus) return 0;
            fat_set_next_cluster(d, curr_clus, next_clus);
            curr_clus = next_clus;
        }
    }

    return 1;
}

int fs_rmdir(const char* path) {
    if (!SYS_TABLE->ata_write_sector) return 0;
    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char fat_name[11];
    FAT32_DirEntry existing;

    if (!resolve_parent_dir(path, &d, &parent_clus, fat_name)) return 0;
    if (!find_in_dir(d, parent_clus, fat_name, &existing)) return 0;
    if (!(existing.attr & 0x10)) return 0;

    uint32_t dir_clus = ((uint32_t)existing.fst_clus_hi << 16) | existing.fst_clus_lo;
    if (dir_clus < 2) return 0;

    // Check that the folder is empty (it only contains '.' and '..')
    uint32_t check_clus = dir_clus;
    while (check_clus >= 2 && check_clus < 0x0FFFFFF8) {
        uint8_t dir_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (check_clus - 2), dir_buf)) return 0;
        FAT32_DirEntry* sub = (FAT32_DirEntry*)dir_buf;
        int end_of_dir = 0;

        for (int i = 0; i < 16; i++) {
            uint8_t first = (uint8_t)sub[i].name[0];
            if (first == 0x00) { end_of_dir = 1; break; }
            if (first == 0xE5 || sub[i].attr == 0x0F || (sub[i].attr & 0x08)) continue;
            if (first == '.') continue;
            return 0; // The folder is not empty
        }
        if (end_of_dir) break;

        uint32_t fat_sec = d->fat_start + (check_clus * 4) / 512;
        uint32_t fat_off = (check_clus * 4) % 512;
        uint8_t fat_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) break;
        check_clus = (*(uint32_t*)(fat_buf + fat_off)) & 0x0FFFFFFF;
    }

    // Mark the folder as deleted in the parent directory
    uint32_t curr_clus = parent_clus;
    int found = 0;
    while (curr_clus >= 2 && curr_clus < 0x0FFFFFF8 && !found) {
        uint8_t sec_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (curr_clus - 2), sec_buf)) return 0;

        FAT32_DirEntry* ent = (FAT32_DirEntry*)sec_buf;
        for (int i = 0; i < 16; i++) {
            if (mem_eq(ent[i].name, fat_name, 11)) {
                ent[i].name[0] = 0xE5;
                found = 1;
                break;
            }
        }
        if (found) {
            if (!SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (curr_clus - 2), sec_buf)) return 0;
            break;
        }

        uint32_t fat_sec = d->fat_start + (curr_clus * 4) / 512;
        uint32_t fat_off = (curr_clus * 4) % 512;
        uint8_t fat_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) break;
        curr_clus = (*(uint32_t*)(fat_buf + fat_off)) & 0x0FFFFFFF;
    }
    if (!found) return 0;

    // Free up the deleted folder's clusters in the FAT table
    fat_free_chain(d, dir_clus);
    return 1;
}


int fs_delete_file(const char* path) {
    if (!SYS_TABLE->ata_write_sector) return 0;
    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char fat_name[11];
    FAT32_DirEntry existing;

    if (!resolve_parent_dir(path, &d, &parent_clus, fat_name)) return 0;
    if (!find_in_dir(d, parent_clus, fat_name, &existing)) return 0;
    if (existing.attr & 0x10) return 0;

    // Mark the file as deleted in the parent directory (bypassing the cluster chain)
    uint32_t curr_clus = parent_clus;
    int found = 0;
    while (curr_clus >= 2 && curr_clus < 0x0FFFFFF8 && !found) {
        uint8_t sec_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (curr_clus - 2), sec_buf)) return 0;

        FAT32_DirEntry* ent = (FAT32_DirEntry*)sec_buf;
        for (int i = 0; i < 16; i++) {
            if (mem_eq(ent[i].name, fat_name, 11)) {
                ent[i].name[0] = 0xE5;
                found = 1;
                break;
            }
        }
        if (found) {
            if (!SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (curr_clus - 2), sec_buf)) return 0;
            break;
        }

        uint32_t fat_sec = d->fat_start + (curr_clus * 4) / 512;
        uint32_t fat_off = (curr_clus * 4) % 512;
        uint8_t fat_buf[512];
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, fat_buf)) break;
        curr_clus = (*(uint32_t*)(fat_buf + fat_off)) & 0x0FFFFFFF;
    }
    if (!found) return 0;

    // Free up a chain of file clusters in the FAT table
    uint32_t file_clus = ((uint32_t)existing.fst_clus_hi << 16) | existing.fst_clus_lo;
    if (file_clus >= 2) {
        fat_free_chain(d, file_clus);
    }

    return 1;
}

int fs_rename_file(const char* old_path, const char* new_name) {
    if (!SYS_TABLE->ata_write_sector || !new_name || !new_name[0]) return 0;
    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char old_fat_name[11];
    char new_fat_name[11];
    FAT32_DirEntry existing;

    if (!resolve_parent_dir(old_path, &d, &parent_clus, old_fat_name)) return 0;
    if (!find_in_dir(d, parent_clus, old_fat_name, &existing)) return 0;

    // Format the new name directly into 11 bytes of FAT 8.3 (padded with spaces)
    for (int i = 0; i < 11; i++) new_fat_name[i] = ' ';

    int pos = 0;
    int in_ext = 0;
    for (int i = 0; new_name[i] != '\0'; i++) {
        char c = new_name[i];
        if (c == '.') {
            if (in_ext) break;
            in_ext = 1;
            pos = 8;
            continue;
        }
        if (c >= 'a' && c <= 'z') c -= 32; // Convert to uppercase

        if (!in_ext && pos < 8) {
            new_fat_name[pos++] = c;
        } else if (in_ext && pos < 11) {
            new_fat_name[pos++] = c;
        }
    }

    // Check that the file with the new name is not already occupied
    if (find_in_dir(d, parent_clus, new_fat_name, &existing)) return 0;

    uint8_t sec_buf[512];
    if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (parent_clus - 2), sec_buf)) return 0;

    FAT32_DirEntry* ent = (FAT32_DirEntry*)sec_buf;
    int found = 0;
    for (int i = 0; i < 16; i++) {
        if (mem_eq(ent[i].name, old_fat_name, 11)) {
            for (int j = 0; j < 11; j++) ent[i].name[j] = new_fat_name[j];
            found = 1;
            break;
        }
    }
    if (!found) return 0;

    return SYS_TABLE->ata_write_sector(d->ata_drive, d->data_start + (parent_clus - 2), sec_buf);
}

int fs_read_file(const char* path, uint8_t* out_buf, uint32_t max_size, uint32_t* out_size) {
    if (!out_buf || max_size == 0) return 0;

    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char fat_name[11];
    FAT32_DirEntry entry;

    if (!resolve_parent_dir(path, &d, &parent_clus, fat_name)) return 0;
    if (!find_in_dir(d, parent_clus, fat_name, &entry) || (entry.attr & 0x10)) return 0;

    uint32_t clus = ((uint32_t)entry.fst_clus_hi << 16) | entry.fst_clus_lo;
    uint32_t target_size = (entry.file_size < max_size) ? entry.file_size : max_size;
    uint32_t bytes_read = 0;
    uint8_t  sec[512];

    while (clus >= 2 && clus < 0x0FFFFFF8 && bytes_read < target_size) {
        if (!SYS_TABLE->ata_read_sector(d->ata_drive, d->data_start + (clus - 2), sec)) {
            return 0;
        }

        uint32_t chunk = target_size - bytes_read;
        if (chunk > 512) chunk = 512;

        for (uint32_t i = 0; i < chunk; i++) {
            out_buf[bytes_read + i] = sec[i];
        }
        bytes_read += chunk;

        // Read the next file cluster from the FAT32 table
        uint32_t fat_offset = clus * 4;
        uint32_t fat_sec    = d->fat_start + (fat_offset / 512);
        uint32_t ent_offset = fat_offset % 512;

        if (!SYS_TABLE->ata_read_sector(d->ata_drive, fat_sec, sec)) {
            return 0;
        }
        clus = (*(uint32_t*)(sec + ent_offset)) & 0x0FFFFFFF;
    }

    if (out_size) *out_size = bytes_read;
    return 1;
}

int fs_list_entry(const char* dir_path, uint32_t index, char* out_name13, uint8_t* out_attr, uint32_t* out_size) {
    if (!SYS_TABLE->ata_read_sector) return 0;
    int drv = current_drive;
    const char* p = dir_path;
    if (p[0] && p[1] == ':') {
        char up = to_upper(p[0]);
        if (up < 'A' || up > 'Z') return 0;
        drv = up - 'A';
        p += 2;
    }
    if (!drives[drv].active) return 0;

    LogicalDrive* d = &drives[drv];
    uint32_t cluster = 2;
    char fat_name[11];
    FAT32_DirEntry entry;
    while ((p = next_path_segment(p, fat_name)) != 0) {
        if (!find_in_dir(d, cluster, fat_name, &entry) || !(entry.attr & 0x10)) return 0;
        cluster = ((uint32_t)entry.fst_clus_hi << 16) | entry.fst_clus_lo;
        if (cluster == 0) cluster = 2;
    }

    if (index == 0xFFFFFFFF) return 1;

    uint8_t sec_buf[512], fat_buf[512];
    uint32_t cached_fat_sec = 0xFFFFFFFF, cur_idx = 0;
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

    LogicalDrive* d = 0;
    uint32_t parent_clus = 2;
    char fat_name[11];
    FAT32_DirEntry entry;

    if (!resolve_parent_dir(path, &d, &parent_clus, fat_name)) return 0;
    if (!find_in_dir(d, parent_clus, fat_name, &entry) || (entry.attr & 0x10)) return 0;
    if (entry.file_size < sizeof(AkrylHeader) || load_addr + entry.file_size >= SAFE_MEMORY_LIMIT) return 0;

    uint8_t* dest = (uint8_t*)load_addr;
    uint8_t fat_buf[512];
    uint32_t cached_fat_sec = 0xFFFFFFFF;
    uint32_t fclus = ((uint32_t)entry.fst_clus_hi << 16) | entry.fst_clus_lo;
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

int driver_main(void) {
    SYS_TABLE->fs_init            = fs_init;
    SYS_TABLE->fs_load_exec       = fs_load_exec;
    SYS_TABLE->fs_get_drive       = fs_get_current_drive;
    SYS_TABLE->fs_set_drive       = fs_set_current_drive;
    SYS_TABLE->fs_get_drives_mask = fs_get_drives_mask;
    SYS_TABLE->fs_list_entry      = fs_list_entry;
    SYS_TABLE->fs_mkdir           = fs_mkdir;
    SYS_TABLE->fs_rmdir           = fs_rmdir;
    SYS_TABLE->fs_write_file      = fs_write_file;
    SYS_TABLE->fs_read_file       = fs_read_file;
    SYS_TABLE->fs_delete_file     = fs_delete_file;
    SYS_TABLE->fs_rename_file     = fs_rename_file;
    return 1;
}
