NASM     = nasm
CC       = gcc
QEMU     = "C:\Program Files\qemu\qemu-system-i386.exe"
QEMU_IMG = "C:\Program Files\qemu\qemu-img.exe"

BUILD_DIR  = build
OBJ_DIR    = $(BUILD_DIR)\obj
LOADER_DIR = akrloader
KERNEL_DIR = Akrylkernel
HAL_DIR    = $(KERNEL_DIR)\hal
DRV_DIR    = Drivers
PROG_DIR   = Programs
TOOLS_DIR  = tools

CFLAGS = -m32 -ffreestanding -fno-pie -fno-pic -fno-stack-protector -mno-mmx -mno-sse -mno-sse2 -O1 -fno-ipa-ra -Wall -I$(KERNEL_DIR) -I$(DRV_DIR)

MBR_BIN      = $(BUILD_DIR)\mbr.bin
VBR_BIN      = $(BUILD_DIR)\vbr.bin
AKRLDR_BIN   = $(BUILD_DIR)\akrldr.bin
KERNEL_KRN   = $(BUILD_DIR)\akrylos.krn
SESMGR_KRN   = $(BUILD_DIR)\sesmgr.krn
HAL_LBA      = $(BUILD_DIR)\hal.lba
FAT32_ADR    = $(BUILD_DIR)\fat32.adr
KEYBOARD_ADR = $(BUILD_DIR)\keyboard.adr
SHELL_PRG    = $(BUILD_DIR)\shell.prg
CALC_PRG     = $(BUILD_DIR)\calc.prg
MATRIX_PRG   = $(BUILD_DIR)\matrix.prg
AI_PRG       = $(BUILD_DIR)\ai.prg
MKIMAGE      = $(OBJ_DIR)\mkimage.exe
PE2AKRYL     = $(OBJ_DIR)\pe2akryl.exe
OS_IMAGE     = $(BUILD_DIR)\AkrylOS.img
VDI_DISK     = $(BUILD_DIR)\AkrylOS.vdi
VMDK_DISK    = $(BUILD_DIR)\AkrylOS.vmdk

HAL_OBJS     = $(OBJ_DIR)\hal.o \
               $(OBJ_DIR)\idt.o \
               $(OBJ_DIR)\ata.o \
               $(OBJ_DIR)\power.o

all: $(OS_IMAGE)
	$(QEMU) -hda $(OS_IMAGE)

$(BUILD_DIR):
	@if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)

$(OBJ_DIR): | $(BUILD_DIR)
	@if not exist $(OBJ_DIR) mkdir $(OBJ_DIR)

# 1. Загрузчики (MBR + VBR + AKRLDR)
$(MBR_BIN): $(LOADER_DIR)\mbr.asm | $(BUILD_DIR)
	$(NASM) -f bin $< -o $@

$(VBR_BIN): $(LOADER_DIR)\boot_vbr.asm | $(BUILD_DIR)
	$(NASM) -f bin $< -o $@

$(AKRLDR_BIN): $(LOADER_DIR)\akrldr.asm | $(BUILD_DIR)
	$(NASM) -f bin $< -o $@

# 2. Утилиты сборки
$(MKIMAGE): $(TOOLS_DIR)\mkimage.c | $(OBJ_DIR)
	$(CC) $< -o $@

$(PE2AKRYL): $(TOOLS_DIR)\pe2akryl.c | $(OBJ_DIR)
	$(CC) $< -o $@

# 3. Чистое ядро AKRYLOS.KRN (0x10000)
$(OBJ_DIR)\k_entry.o: $(KERNEL_DIR)\entry.asm | $(OBJ_DIR)
	$(NASM) -f win32 $< -o $@

$(OBJ_DIR)\kernel.o: $(KERNEL_DIR)\kernel.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL_KRN): $(OBJ_DIR)\k_entry.o $(OBJ_DIR)\kernel.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x10000 -Wl,-e,_kernel_start $(OBJ_DIR)\k_entry.o $(OBJ_DIR)\kernel.o -o $(OBJ_DIR)\kernel.exe
	$(PE2AKRYL) $(OBJ_DIR)\kernel.exe $@ 1

# 4. Библиотека HAL (C:\AKRYLOS\HAL.LBA, 0x20000, Тип 4)
$(OBJ_DIR)\hal.o: $(HAL_DIR)\hal.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\idt.o: $(HAL_DIR)\idt.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\ata.o: $(HAL_DIR)\ata.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\power.o: $(HAL_DIR)\power.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(HAL_LBA): $(HAL_OBJS) $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x20000 -Wl,-e,_hal_init $(HAL_OBJS) -o $(OBJ_DIR)\hal.exe
	$(PE2AKRYL) $(OBJ_DIR)\hal.exe $@ 4

# 5. Драйвер FAT32 (C:\AKRYLOS\DRIVERS\FAT32.ADR, 0x30000, Тип 2)
$(OBJ_DIR)\fat32.o: $(DRV_DIR)\fat32.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(FAT32_ADR): $(OBJ_DIR)\fat32.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x30000 -Wl,-e,_driver_main $(OBJ_DIR)\fat32.o -o $(OBJ_DIR)\fat32.exe
	$(PE2AKRYL) $(OBJ_DIR)\fat32.exe $@ 2

# 6. Драйвер клавиатуры (C:\AKRYLOS\DRIVERS\KEYBOARD.ADR, 0x40000, Тип 2)
$(OBJ_DIR)\keyboard.o: $(DRV_DIR)\keyboard.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(KEYBOARD_ADR): $(OBJ_DIR)\keyboard.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x40000 -Wl,-e,_driver_main $(OBJ_DIR)\keyboard.o -o $(OBJ_DIR)\keyboard.exe
	$(PE2AKRYL) $(OBJ_DIR)\keyboard.exe $@ 2

# 7. Менеджер сессий SESMGR.KRN (C:\AKRYLOS\SESMGR.KRN, 0x50000, Тип 1)
$(OBJ_DIR)\sesmgr.o: $(KERNEL_DIR)\sesmgr.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SESMGR_KRN): $(OBJ_DIR)\sesmgr.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x50000 -Wl,-e,_sesmgr_main $(OBJ_DIR)\sesmgr.o -o $(OBJ_DIR)\sesmgr.exe
	$(PE2AKRYL) $(OBJ_DIR)\sesmgr.exe $@ 1

# 8. Системная консоль SHELL.PRG (C:\AKRYLOS\SHELL.PRG, 0x60000, Тип 3)
$(OBJ_DIR)\shell.o: $(KERNEL_DIR)\nativeshell\shell.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SHELL_PRG): $(OBJ_DIR)\shell.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x60000 -Wl,-e,_shell_main $(OBJ_DIR)\shell.o -o $(OBJ_DIR)\shell.exe
	$(PE2AKRYL) $(OBJ_DIR)\shell.exe $@ 3

# 9. Внешние программы (C:\AKRYLOS\*.PRG, 0x70000, Тип 3)
$(OBJ_DIR)\calc.o: $(PROG_DIR)\calc.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(CALC_PRG): $(OBJ_DIR)\calc.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x70000 -Wl,-e,_prog_main $(OBJ_DIR)\calc.o -o $(OBJ_DIR)\calc.exe
	$(PE2AKRYL) $(OBJ_DIR)\calc.exe $@ 3

$(OBJ_DIR)\matrix.o: $(PROG_DIR)\matrix.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(MATRIX_PRG): $(OBJ_DIR)\matrix.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x70000 -Wl,-e,_prog_main $(OBJ_DIR)\matrix.o -o $(OBJ_DIR)\matrix.exe
	$(PE2AKRYL) $(OBJ_DIR)\matrix.exe $@ 3

$(OBJ_DIR)\ai.o: $(PROG_DIR)\ai.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(AI_PRG): $(OBJ_DIR)\ai.o $(PE2AKRYL)
	$(CC) -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--image-base,0x70000 -Wl,-e,_prog_main $(OBJ_DIR)\ai.o -o $(OBJ_DIR)\ai.exe
	$(PE2AKRYL) $(OBJ_DIR)\ai.exe $@ 3

# 10. Итоговые образы диска (.img, .vdi, .vmdk)
$(OS_IMAGE): $(MBR_BIN) $(VBR_BIN) $(AKRLDR_BIN) $(KERNEL_KRN) $(SESMGR_KRN) $(SHELL_PRG) $(HAL_LBA) $(FAT32_ADR) $(KEYBOARD_ADR) $(CALC_PRG) $(MATRIX_PRG) $(AI_PRG) $(MKIMAGE)
	$(MKIMAGE)
	@if exist $(VDI_DISK) del /q $(VDI_DISK)
	@if exist $(VMDK_DISK) del /q $(VMDK_DISK)
	$(QEMU_IMG) convert -f raw -O vdi $(OS_IMAGE) $(VDI_DISK)
	$(QEMU_IMG) convert -f raw -O vmdk -o adapter_type=ide $(OS_IMAGE) $(VMDK_DISK)

Debug: all
Release: all

clean:
	@if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)

.PHONY: all Debug Release clean
