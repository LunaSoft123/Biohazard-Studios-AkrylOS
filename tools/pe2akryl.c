#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define AKRN_MAGIC 0x4E524B41 // "AKRN"

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;        // "AKRN"
    uint32_t entry_offset; // RVA точки входа
    uint32_t image_size;   // Виртуальный размер образа в памяти
    uint8_t  type;         // 1=KRN, 2=ADR, 3=PRG, 4=LBA
    uint8_t  reserved;
    uint16_t image_base_hi; // Старшие 16 бит ImageBase (например, 0x3000 для 0x30000000)
} AkrylModHeader;

typedef struct {
    uint16_t e_magic;
    uint8_t  pad[58];
    uint32_t e_lfanew;
} DOS_Header;

typedef struct {
    uint16_t Machine;
    uint16_t NumberOfSections;
    uint32_t TimeDateStamp;
    uint32_t PointerToSymbolTable;
    uint32_t NumberOfSymbols;
    uint16_t SizeOfOptionalHeader;
    uint16_t Characteristics;
} COFF_Header;

typedef struct {
    uint16_t Magic;
    uint8_t  pad1[14];
    uint32_t AddressOfEntryPoint;
    uint32_t BaseOfCode;
    uint32_t BaseOfData;
    uint32_t ImageBase;
    uint32_t SectionAlignment;
    uint32_t FileAlignment;
    uint8_t  pad2[16];
    uint32_t SizeOfImage;
    uint32_t SizeOfHeaders;
} PE_OptHeader;

typedef struct {
    char     Name[8];
    uint32_t VirtualSize;
    uint32_t VirtualAddress;
    uint32_t SizeOfRawData;
    uint32_t PointerToRawData;
    uint8_t  pad[16];
} Section_Header;
#pragma pack(pop)

int main(int argc, char** argv) {
    if (argc < 4) return 1;

    FILE* fin = fopen(argv[1], "rb");
    if (!fin) return 1;

    fseek(fin, 0, SEEK_END);
    long pe_size = ftell(fin);
    fseek(fin, 0, SEEK_SET);

    uint8_t* pe = (uint8_t*)malloc(pe_size);
    fread(pe, 1, pe_size, fin);
    fclose(fin);

    DOS_Header* dos = (DOS_Header*)pe;
    COFF_Header* coff = (COFF_Header*)(pe + dos->e_lfanew + 4);
    PE_OptHeader* opt = (PE_OptHeader*)((uint8_t*)coff + sizeof(COFF_Header));
    Section_Header* sec = (Section_Header*)((uint8_t*)opt + coff->SizeOfOptionalHeader);

    uint8_t* img = (uint8_t*)calloc(1, opt->SizeOfImage);
    for (uint16_t i = 0; i < coff->NumberOfSections; i++) {
        if (sec[i].SizeOfRawData > 0 && sec[i].PointerToRawData > 0) {
            uint32_t sz = sec[i].SizeOfRawData;
            if (sec[i].VirtualAddress + sz > opt->SizeOfImage)
                sz = opt->SizeOfImage - sec[i].VirtualAddress;
            memcpy(img + sec[i].VirtualAddress, pe + sec[i].PointerToRawData, sz);
        }
    }

    AkrylModHeader hdr = {
        .magic = AKRN_MAGIC,
        .entry_offset = opt->AddressOfEntryPoint,
        .image_size = opt->SizeOfImage,
        .type = (uint8_t)atoi(argv[3]),
        .reserved = 0,
        .image_base_hi = (uint16_t)(opt->ImageBase >> 16)
    };
    memcpy(img, &hdr, sizeof(hdr));

    FILE* fout = fopen(argv[2], "wb");
    fwrite(img, 1, opt->SizeOfImage, fout);
    fclose(fout);

    free(img);
    free(pe);
    return 0;
}
