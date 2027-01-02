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
#pragma pack(pop)

static void set_fat_cluster(FILE* img, uint32_t fat_offset, uint32_t cluster, uint32_t val) {
    fseek(img, fat_offset + cluster * 4, SEEK_SET);
    fwrite(&val, 4, 1, img);
    fseek(img, fat_offset + (512 * 512) + cluster * 4, SEEK_SET);
    fwrite(&val, 4, 1, img);
}

static uint32_t get_fat_cluster(FILE* img, uint32_t fat_offset, uint32_t cluster) {
    uint32_t val = 0x0FFFFFFF;
    fseek(img, fat_offset + cluster * 4, SEEK_SET);
    fread(&val, 4, 1, img);
    return val & 0x0FFFFFFF;
}

static void dir_write_entry(FILE* img, uint32_t dir_cluster, const FAT32_DirEntry* entry,
                            uint32_t* next_cluster, uint32_t fat_offset,
                            uint32_t data_offset, uint32_t* dir_entry_index) {
    uint32_t idx = *dir_entry_index;
    uint32_t clus_step = idx / 16;
    uint32_t slot = idx % 16;

    uint32_t cur_clus = dir_cluster;
    for (uint32_t s = 0; s < clus_step; s++) {
        uint32_t nxt = get_fat_cluster(img, fat_offset, cur_clus);
        if (nxt >= 0x0FFFFFF8 || nxt < 2) {
            nxt = (*next_cluster)++;
            uint8_t zero_sec[512] = {0};
            fseek(img, data_offset + (nxt - 2) * 512, SEEK_SET);
            fwrite(zero_sec, 1, 512, img);
            set_fat_cluster(img, fat_offset, cur_clus, nxt);
            set_fat_cluster(img, fat_offset, nxt, 0x0FFFFFFF);
        }
        cur_clus = nxt;
    }

    uint32_t entry_offset = data_offset + (cur_clus - 2) * 512 + slot * sizeof(FAT32_DirEntry);
    fseek(img, entry_offset, SEEK_SET);
    fwrite(entry, sizeof(FAT32_DirEntry), 1, img);
    (*dir_entry_index)++;
}

uint32_t create_dir_fat32(FILE* img, uint32_t parent_cluster, const char* dir_name,
                          uint32_t* next_cluster, uint32_t fat_offset,
                          uint32_t data_offset, uint32_t* parent_entry_idx) {
    uint32_t dir_cluster = (*next_cluster)++;
    set_fat_cluster(img, fat_offset, dir_cluster, 0x0FFFFFFF);

    uint8_t dir_sec[512] = {0};
    FAT32_DirEntry* dot = (FAT32_DirEntry*)dir_sec;
    memcpy(dot[0].name, ".          ", 11);
    dot[0].attr = 0x10;
    dot[0].fst_clus_hi = (uint16_t)(dir_cluster >> 16);
    dot[0].fst_clus_lo = (uint16_t)(dir_cluster & 0xFFFF);

    uint32_t up_clus = (parent_cluster == 2) ? 0 : parent_cluster;
    memcpy(dot[1].name, "..         ", 11);
    dot[1].attr = 0x10;
    dot[1].fst_clus_hi = (uint16_t)(up_clus >> 16);
    dot[1].fst_clus_lo = (uint16_t)(up_clus & 0xFFFF);

    fseek(img, data_offset + (dir_cluster - 2) * 512, SEEK_SET);
    fwrite(dir_sec, 1, 512, img);

    FAT32_DirEntry entry;
    memset(&entry, 0, sizeof(FAT32_DirEntry));
    memcpy(entry.name, dir_name, 11);
    entry.attr = 0x10;
    entry.fst_clus_hi = (uint16_t)(dir_cluster >> 16);
    entry.fst_clus_lo = (uint16_t)(dir_cluster & 0xFFFF);

    dir_write_entry(img, parent_cluster, &entry, next_cluster, fat_offset, data_offset, parent_entry_idx);
    return dir_cluster;
}

int add_file_to_dir(FILE* img, uint32_t dir_cluster, const char* src_path, const char* fat_name,
                    uint32_t* next_cluster, uint32_t fat_offset,
                    uint32_t data_offset, uint32_t* dir_entry_index) {
    FILE* f = fopen(src_path, "rb");
    if (!f) return 0;

    fseek(f, 0, SEEK_END);
    uint32_t size = (uint32_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size == 0) { fclose(f); return 0; }

    uint8_t* buffer = (uint8_t*)malloc(size);
    fread(buffer, 1, size, f);
    fclose(f);

    uint32_t start_cluster = *next_cluster;
    uint32_t clusters_needed = (size + 511) / 512;
    *next_cluster += clusters_needed;

    fseek(img, data_offset + (start_cluster - 2) * 512, SEEK_SET);
    fwrite(buffer, 1, size, img);
    free(buffer);

    for (uint32_t i = 0; i < clusters_needed; i++) {
        uint32_t current = start_cluster + i;
        uint32_t next_val = (i == clusters_needed - 1) ? 0x0FFFFFFF : (current + 1);
        set_fat_cluster(img, fat_offset, current, next_val);
    }

    FAT32_DirEntry entry;
    memset(&entry, 0, sizeof(FAT32_DirEntry));
    memcpy(entry.name, fat_name, 11);
    entry.attr = 0x20;
    entry.fst_clus_hi = (uint16_t)(start_cluster >> 16);
    entry.fst_clus_lo = (uint16_t)(start_cluster & 0xFFFF);
    entry.file_size = size;

    dir_write_entry(img, dir_cluster, &entry, next_cluster, fat_offset, data_offset, dir_entry_index);
    return 1;
}

int main(void) {
    const uint32_t TOTAL_SECTORS     = 65536;
    const uint32_t PART_START_SECTOR = 2048;
    const uint32_t RESERVED_SECTORS  = 32;
    const uint32_t FAT_SIZE_SECTORS  = 512;

    FILE* img = fopen("build/AkrylOS.img", "wb+");
    if (!img) return 1;

    uint8_t zero[512] = {0};
    for (uint32_t i = 0; i < TOTAL_SECTORS; i++) fwrite(zero, 1, 512, img);

    FILE* mbr = fopen("build/mbr.bin", "rb");
    if (!mbr) { fclose(img); return 1; }
    uint8_t mbr_sector[512] = {0};
    fread(mbr_sector, 1, 512, mbr);
    fclose(mbr);
    fseek(img, 0, SEEK_SET);
    fwrite(mbr_sector, 1, 512, img);

    FILE* vbr = fopen("build/vbr.bin", "rb");
    if (!vbr) { fclose(img); return 1; }
    uint8_t boot_sector[512] = {0};
    fread(boot_sector, 1, 512, vbr);
    fclose(vbr);

    uint32_t part_byte_offset = PART_START_SECTOR * 512;
    fseek(img, part_byte_offset, SEEK_SET);
    fwrite(boot_sector, 1, 512, img);

    uint32_t fat_offset = part_byte_offset + (RESERVED_SECTORS * 512);
    uint32_t fat_init[3] = {0x0FFFFFF8, 0x0FFFFFFF, 0x0FFFFFFF};
    fseek(img, fat_offset, SEEK_SET);
    fwrite(fat_init, 4, 3, img);
    fseek(img, fat_offset + (FAT_SIZE_SECTORS * 512), SEEK_SET);
    fwrite(fat_init, 4, 3, img);

    uint32_t data_offset  = part_byte_offset + ((RESERVED_SECTORS + 2 * FAT_SIZE_SECTORS) * 512);
    uint32_t next_cluster = 3;
    uint32_t root_idx     = 0;

    add_file_to_dir(img, 2, "build/akrldr.bin", "AKRLDR  BIN", &next_cluster, fat_offset, data_offset, &root_idx);

    add_file_to_dir(img, 2, "ConfigSystem/LinksPrograms/imagev.lik", "IMGVIEW LIK", &next_cluster, fat_offset, data_offset, &root_idx);

    uint32_t samples_clus = create_dir_fat32(img, 2, "SAMPLES    ", &next_cluster, fat_offset, data_offset, &root_idx);
    uint32_t samples_idx  = 2;

    add_file_to_dir(img, samples_clus, "Samples/music.wav", "MUSIC   WAV", &next_cluster, fat_offset, data_offset, &samples_idx);

    uint32_t akrylos_clus = create_dir_fat32(img, 2, "AKRYLOS    ", &next_cluster, fat_offset, data_offset, &root_idx);
    uint32_t akrylos_idx  = 2;

    add_file_to_dir(img, akrylos_clus, "build/akrylos.krn", "AKRYLOS KRN", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/hal.lba",     "HAL     LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/akrnlib.lba", "AKRNLIB LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/bootdisp.lba","BOOTDISPLBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/sesmgr.krn",  "SESMGR  KRN", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/matrix.prg",  "MATRIX  PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/spktest.prg", "SPKTEST PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/krnagui.adr", "KRNAGUI ADR", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/krnahst.krn", "KRNAHST KRN", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/aiesrv.prg",  "AIESRV  PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/setosui.lba", "SETOSUI LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/aielib.lba",  "AIELIB  LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/command.prg", "COMMAND PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/calc.prg",    "CALC    PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/adpleng.lba",  "ADPLENG LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/sysres.lba",   "SYSRES  LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/adiopler.prg", "ADIOPLERPRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/desktop.prg",  "DESKTOP PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/filemgr.prg",  "FILEMGR PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/imgview.prg",  "IMGVIEW PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/pnteng.lba",   "PNTENG  LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/paint.prg",    "PAINT   PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/taskman.prg",  "TASKMAN PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/notepad.prg",  "NOTEPAD PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/runlba.prg",   "RUNLBA  PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/aiecon.lba",   "AIECON  LBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/shell.prg",    "SHELL   PRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/logaklib.lba", "LOGAKLIBLBA", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/logonsrv.prg", "LOGONSRVPRG", &next_cluster, fat_offset, data_offset, &akrylos_idx);

    add_file_to_dir(img, akrylos_clus, "build/sysinfo.set",  "SYSINFO SET", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    add_file_to_dir(img, akrylos_clus, "build/userset.set",  "USERSET SET", &next_cluster, fat_offset, data_offset, &akrylos_idx);

    uint32_t pictures_clus = create_dir_fat32(img, akrylos_clus, "PICTURES   ", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    uint32_t pictures_idx  = 2;

    add_file_to_dir(img, pictures_clus, "Pictures/picture.bmp", "PICTURE BMP", &next_cluster, fat_offset, data_offset, &pictures_idx);

    uint32_t config_clus = create_dir_fat32(img, akrylos_clus, "CONFIG     ", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    uint32_t config_idx  = 2;

    add_file_to_dir(img, config_clus, "ConfigSystem/drivers.cfg", "DRIVERS CFG", &next_cluster, fat_offset, data_offset, &config_idx);
    add_file_to_dir(img, config_clus, "ConfigSystem/bootdisp.cfg", "BOOTDISPCFG", &next_cluster, fat_offset, data_offset, &config_idx);
    add_file_to_dir(img, config_clus, "ConfigSystem/logonsrv.cfg", "LOGONSRVCFG", &next_cluster, fat_offset, data_offset, &config_idx);

    uint32_t fonts_clus = create_dir_fat32(img, akrylos_clus, "FONTS      ", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    uint32_t fonts_idx  = 2;

    add_file_to_dir(img, fonts_clus, "Fonts/BOLD.CHR", "BOLD    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/EURO.CHR", "EURO    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/GOTH.CHR", "GOTH    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/LCOM.CHR", "LCOM    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/LITT.CHR", "LITT    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/SANS.CHR", "SANS    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/SCRI.CHR", "SCRI    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/SIMP.CHR", "SIMP    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/TRIP.CHR", "TRIP    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);
    add_file_to_dir(img, fonts_clus, "Fonts/TSCR.CHR", "TSCR    CHR", &next_cluster, fat_offset, data_offset, &fonts_idx);

    uint32_t sysprof_clus = create_dir_fat32(img, akrylos_clus, "SYSPROF    ", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    uint32_t sysprof_idx  = 2;

    create_dir_fat32(img, sysprof_clus, "DESKTOP    ", &next_cluster, fat_offset, data_offset, &sysprof_idx);
    create_dir_fat32(img, sysprof_clus, "DOCS       ", &next_cluster, fat_offset, data_offset, &sysprof_idx);
    create_dir_fat32(img, sysprof_clus, "MEDIA      ", &next_cluster, fat_offset, data_offset, &sysprof_idx);

    uint32_t usercfg_clus = create_dir_fat32(img, sysprof_clus, "USERCFG    ", &next_cluster, fat_offset, data_offset, &sysprof_idx);
    uint32_t usercfg_idx  = 2;
    add_file_to_dir(img, usercfg_clus, "ConfigSystem/usescfg/coluibg.cfg", "COLUIBG CFG", &next_cluster, fat_offset, data_offset, &usercfg_idx);
    add_file_to_dir(img, usercfg_clus, "ConfigSystem/usescfg/profile.cfg", "PROFILE CFG", &next_cluster, fat_offset, data_offset, &usercfg_idx);

    uint32_t drv_clus = create_dir_fat32(img, akrylos_clus, "DRIVERS    ", &next_cluster, fat_offset, data_offset, &akrylos_idx);
    uint32_t drv_idx  = 2;
    add_file_to_dir(img, drv_clus, "build/ata.adr",      "ATA     ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/keyboard.adr", "KEYBOARDADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/fat32.adr",    "FAT32   ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/time.adr",     "TIME    ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/cpuid.adr",    "CPUID   ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/pci.adr",      "PCI     ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/acpi.adr",     "ACPI    ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/sata.adr",     "SATA    ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/ramdisk.adr",  "RAMDISK ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/speaker.adr",  "SPEAKER ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/simpdisp.adr", "SIMPDISPADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/usb_ehci.adr", "USB_EHCIADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/mouse.adr",    "MOUSE   ADR", &next_cluster, fat_offset, data_offset, &drv_idx);
    add_file_to_dir(img, drv_clus, "build/vesadisp.adr", "VESADISPADR", &next_cluster, fat_offset, data_offset, &drv_idx);


    uint32_t prog_clus = create_dir_fat32(img, 2, "PROGRAMS   ", &next_cluster, fat_offset, data_offset, &root_idx);
    uint32_t prog_idx  = 2;
    add_file_to_dir(img, prog_clus, "build/snake.prg", "SNAKE   PRG", &next_cluster, fat_offset, data_offset, &prog_idx);
    add_file_to_dir(img, prog_clus, "build/startgui.prg", "STARTGUIPRG", &next_cluster, fat_offset, data_offset, &prog_idx);
    add_file_to_dir(img, prog_clus, "build/hello.prg",    "HELLO   PRG", &next_cluster, fat_offset, data_offset, &prog_idx);


    uint32_t users_clus = create_dir_fat32(img, 2, "USERS      ", &next_cluster, fat_offset, data_offset, &root_idx);
    uint32_t users_idx  = 2;

    uint32_t utest_clus = create_dir_fat32(img, users_clus, "USERTEST   ", &next_cluster, fat_offset, data_offset, &users_idx);
    uint32_t utest_idx  = 2;

    create_dir_fat32(img, utest_clus, "DESKTOP    ", &next_cluster, fat_offset, data_offset, &utest_idx);
    create_dir_fat32(img, utest_clus, "DOCS       ", &next_cluster, fat_offset, data_offset, &utest_idx);
    create_dir_fat32(img, utest_clus, "MEDIA      ", &next_cluster, fat_offset, data_offset, &utest_idx);

    uint32_t utest_cfg_clus = create_dir_fat32(img, utest_clus, "USERCFG    ", &next_cluster, fat_offset, data_offset, &utest_idx);
    uint32_t utest_cfg_idx  = 2;
    add_file_to_dir(img, utest_cfg_clus, "ConfigSystem/usescfg/coluibg.cfg", "COLUIBG CFG", &next_cluster, fat_offset, data_offset, &utest_cfg_idx);
    add_file_to_dir(img, utest_cfg_clus, "ConfigSystem/usescfg/profile.cfg", "PROFILE CFG", &next_cluster, fat_offset, data_offset, &utest_cfg_idx);

    fclose(img);
    return 0;
}
