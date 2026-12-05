#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#pragma pack(push, 1)
typedef struct {
    uint16_t e_magic;
    uint8_t  pad[58];
    uint32_t e_lfanew;
} DOS_Header;

typedef struct {
    uint32_t Signature;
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
} Optional_Header32;

typedef struct {
    char     Name[8];
    uint32_t VirtualSize;
    uint32_t VirtualAddress;
    uint32_t SizeOfRawData;
    uint32_t PointerToRawData;
    uint8_t  pad[12];
    uint32_t Characteristics;
} Section_Header;
#pragma pack(pop)

int main(int argc, char** argv) {
    if (argc < 3) {
        printf("Usage: pe2akryl <input.exe> <output.krn>\n");
        return 1;
    }

    FILE* f = fopen(argv[1], "rb");
    if (!f) { printf("[ERR] Cannot open %s\n", argv[1]); return 1; }

    fseek(f, 0, SEEK_END);
    uint32_t fsize = ftell(f);
    fseek(f, 0, SEEK_SET);

    uint8_t* pe = (uint8_t*)malloc(fsize);
    fread(pe, 1, fsize, f);
    fclose(f);

    DOS_Header* dos = (DOS_Header*)pe;
    COFF_Header* coff = (COFF_Header*)(pe + dos->e_lfanew);
    Optional_Header32* opt = (Optional_Header32*)((uint8_t*)coff + sizeof(COFF_Header));
    Section_Header* sec = (Section_Header*)((uint8_t*)opt + coff->SizeOfOptionalHeader);

    // Создаем чистый образ в памяти точно такого размера, как в виртуальной памяти CPU
    uint32_t out_size = opt->SizeOfImage;
    uint8_t* out_buf = (uint8_t*)calloc(1, out_size);

    // Копируем каждую секцию ровно на её виртуальный адрес (никаких сдвигов строк!)
    for (int i = 0; i < coff->NumberOfSections; i++) {
        if (sec[i].SizeOfRawData > 0 && sec[i].PointerToRawData > 0) {
            uint32_t copy_size = sec[i].SizeOfRawData;
            if (sec[i].VirtualAddress + copy_size > out_size) {
                copy_size = out_size - sec[i].VirtualAddress;
            }
            memcpy(out_buf + sec[i].VirtualAddress, pe + sec[i].PointerToRawData, copy_size);
        }
    }

    // В начало файла (первые 16 байт, вместо DOS-заголовка) пишем ваш AkrylHeader!
    memcpy(out_buf + 0, "AKRN", 4);
    *(uint32_t*)(out_buf + 4) = opt->AddressOfEntryPoint; // Точный адрес входа!
    *(uint32_t*)(out_buf + 8) = out_size;                 // Реальный размер в памяти
    out_buf[12] = 1;                                      // Тип = 1 (Kernel)

    FILE* out = fopen(argv[2], "wb");
    fwrite(out_buf, 1, out_size, out);
    fclose(out);

    free(pe);
    free(out_buf);
    printf("[OK] Converted %s -> %s (Entry: 0x%X, Size: %u bytes)\n",
           argv[1], argv[2], opt->AddressOfEntryPoint, out_size);
    return 0;
}
