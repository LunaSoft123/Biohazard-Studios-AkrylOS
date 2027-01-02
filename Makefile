NASM     = nasm
CC       = gcc
QEMU     = "C:\Program Files\qemu\qemu-system-i386.exe"
QEMU_IMG = "C:\Program Files\qemu\qemu-img.exe"

BUILD_DIR  = build
OBJ_DIR    = $(BUILD_DIR)\obj
LOADER_DIR = akrloader
KERNEL_DIR = Akrylkernel
HAL_DIR    = $(KERNEL_DIR)\hal
MEM_DIR    = $(KERNEL_DIR)\MemMap
DRV_DIR    = Drivers
PROG_DIR   = Programs
TOOLS_DIR  = tools

CFLAGS  = -m32 -march=i686 -mno-sse -mno-sse2 -ffreestanding -fno-pie -fno-pic -fno-stack-protector -mno-stack-arg-probe -O1 -fno-ipa-ra -Wall -I$(KERNEL_DIR) -I$(DRV_DIR)
LDFLAGS = -m32 -nostdlib -Wl,--disable-reloc-section -Wl,--file-alignment,512 -Wl,--section-alignment,512

MBR_BIN     = $(BUILD_DIR)\mbr.bin
VBR_BIN     = $(BUILD_DIR)\vbr.bin
AKRLDR_BIN  = $(BUILD_DIR)\akrldr.bin
KERNEL_KRN  = $(BUILD_DIR)\akrylos.krn
SESMGR_KRN  = $(BUILD_DIR)\sesmgr.krn
HAL_LBA     = $(BUILD_DIR)\hal.lba
AKRNLIB_LBA = $(BUILD_DIR)\akrnlib.lba
BOOTDISP_LBA = $(BUILD_DIR)\bootdisp.lba
BOOTIA32_EFI = $(BUILD_DIR)\BOOTIA32.EFI

FAT32_ADR    = $(BUILD_DIR)\fat32.adr
KEYBOARD_ADR = $(BUILD_DIR)\keyboard.adr
ATA_ADR      = $(BUILD_DIR)\ata.adr
TIME_ADR     = $(BUILD_DIR)\time.adr
CPUID_ADR    = $(BUILD_DIR)\cpuid.adr
PCI_ADR      = $(BUILD_DIR)\pci.adr
ACPI_ADR     = $(BUILD_DIR)\acpi.adr
SATA_ADR     = $(BUILD_DIR)\sata.adr
RAMDISK_ADR  = $(BUILD_DIR)\ramdisk.adr
SPEAKER_ADR  = $(BUILD_DIR)\speaker.adr
SIMPDISP_ADR = $(BUILD_DIR)\simpdisp.adr
VESADISP_ADR = $(BUILD_DIR)\vesadisp.adr
USB_EHCI_ADR = $(BUILD_DIR)\usb_ehci.adr
MOUSE_ADR    = $(BUILD_DIR)\mouse.adr

CALC_PRG    = $(BUILD_DIR)\calc.prg
ADPLENG_LBA  = $(BUILD_DIR)\adpleng.lba
ADIOPLER_PRG = $(BUILD_DIR)\adiopler.prg
DESKTOP_PRG  = $(BUILD_DIR)\desktop.prg
FILEMGR_PRG  = $(BUILD_DIR)\filemgr.prg
IMGVIEW_PRG  = $(BUILD_DIR)\imgview.prg
PNTENG_LBA   = $(BUILD_DIR)\pnteng.lba
PAINT_PRG    = $(BUILD_DIR)\paint.prg
TASKMAN_PRG  = $(BUILD_DIR)\taskman.prg
NOTEPAD_PRG  = $(BUILD_DIR)\notepad.prg
SETOSUI_LBA = $(BUILD_DIR)\setosui.lba
AIELIB_LBA   = $(BUILD_DIR)\aielib.lba
AIESRV_PRG   = $(BUILD_DIR)\aiesrv.prg
AIECON_LBA = $(BUILD_DIR)\aiecon.lba
RUNLBA_PRG = $(BUILD_DIR)\runlba.prg
SYSRES_LBA   = $(BUILD_DIR)\sysres.lba
COMMAND_PRG   = $(BUILD_DIR)\command.prg
STARTGUI_PRG = $(BUILD_DIR)\startgui.prg
HELLO_PRG    = $(BUILD_DIR)\hello.prg
LOGAKLIB_LBA = $(BUILD_DIR)\logaklib.lba
LOGONSRV_PRG = $(BUILD_DIR)\logonsrv.prg

SYSINFO_SET = $(BUILD_DIR)\sysinfo.set
USERSET_SET = $(BUILD_DIR)\userset.set

MKIMAGE   = $(OBJ_DIR)\mkimage.exe
MKIMAGEUEFI   = $(OBJ_DIR)\mkimageuefi.exe
PE2AKRYL  = $(OBJ_DIR)\pe2akryl.exe
OS_IMAGE  = $(BUILD_DIR)\AkrylOS.img
VDI_DISK  = $(BUILD_DIR)\AkrylOS.vdi
VMDK_DISK = $(BUILD_DIR)\AkrylOS.vmdk

KERNEL_OBJS = $(OBJ_DIR)\k_entry.o \
              $(OBJ_DIR)\kernel.o \
              $(OBJ_DIR)\pmm.o \
              $(OBJ_DIR)\vmm.o \
              $(OBJ_DIR)\kheap.o \
              $(OBJ_DIR)\sched.o

HAL_OBJS = $(OBJ_DIR)\hal.o \
           $(OBJ_DIR)\gdt.o \
           $(OBJ_DIR)\idt.o \
           $(OBJ_DIR)\pit.o \
           $(OBJ_DIR)\power.o

ALL_DRIVERS = $(ATA_ADR) $(KEYBOARD_ADR) $(FAT32_ADR) $(TIME_ADR) $(CPUID_ADR) \
              $(PCI_ADR) $(ACPI_ADR) $(SATA_ADR) $(RAMDISK_ADR) $(SPEAKER_ADR) \
              $(SIMPDISP_ADR) $(VESADISP_ADR) $(USB_EHCI_ADR) $(BOOTDISP_LBA) \
			  $(MOUSE_ADR) $(KRNAGUI_ADR) $(KRNAHST_KRN)

ALL_PROGS = $(SHELL_PRG) $(CALC_PRG) $(MATRIX_PRG) $(AI_PRG) $(SPKTEST_PRG) $(SNAKE_PRG) \
            $(AIELIB_LBA) $(SYSRES_LBA) $(AIECON_LBA) $(AKRNLIB_LBA) $(LOGAKLIB_LBA) \
            $(AIESRV_PRG) $(LOGONSRV_PRG) $(RUNLBA_PRG) $(STARTGUI_PRG) $(COMMAND_PRG) \
            $(ADIOPLER_PRG) $(DESKTOP_PRG) $(FILEMGR_PRG) $(IMGVIEW_PRG) $(SETOSUI_LBA) \
            $(PNTENG_LBA) $(PAINT_PRG) $(SYSINFO_SET) $(TASKMAN_PRG) $(NOTEPAD_PRG) \
            $(USERSET_SET)


all: $(OS_IMAGE)
	-$(QEMU) -m 512M -audiodev sdl,id=snd0 -machine pcspk-audiodev=snd0,acpi=off -device usb-ehci,id=ehci -drive if=none,id=usbstick,file=$(OS_IMAGE),format=raw -device usb-storage,bus=ehci.0,drive=usbstick,bootindex=1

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

$(BOOTIA32_EFI): $(LOADER_DIR)\bootia32.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $(OBJ_DIR)\bootia32.o
	$(CC) -m32 -nostdlib -Wl,--dll -shared -Wl,--subsystem,10 -Wl,-e,_efi_main $(OBJ_DIR)\bootia32.o -o $@

# 2. Утилиты сборки
$(MKIMAGE): $(TOOLS_DIR)\mkimage.c | $(OBJ_DIR)
	$(CC) $< -o $@

$(MKIMAGEUEFI): $(TOOLS_DIR)\mkimageuefi.c | $(OBJ_DIR)
	$(CC) $< -o $@

$(PE2AKRYL): $(TOOLS_DIR)\pe2akryl.c | $(OBJ_DIR)
	$(CC) $< -o $@

# 3. Микроядро AKRYLOS.KRN (0x50000, Тип 1)
$(OBJ_DIR)\k_entry.o: $(KERNEL_DIR)\entry.asm | $(OBJ_DIR)
	$(NASM) -f win32 $< -o $@

$(OBJ_DIR)\kernel.o: $(KERNEL_DIR)\kernel.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\pmm.o: $(MEM_DIR)\pmm.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\vmm.o: $(MEM_DIR)\vmm.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\kheap.o: $(MEM_DIR)\kheap.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\sched.o: Akrylkernel\sched.c Akrylkernel\sched.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL_KRN): $(KERNEL_OBJS) $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x50000 -Wl,-e,_kernel_start $(KERNEL_OBJS) -o $(OBJ_DIR)\kernel.exe
	$(PE2AKRYL) $(OBJ_DIR)\kernel.exe $@ 1

# 4. Библиотека HAL.LBA (0x20000, Тип 4)
$(OBJ_DIR)\hal.o: $(HAL_DIR)\hal.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\gdt.o: $(HAL_DIR)\gdt.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\idt.o: $(HAL_DIR)\idt.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\pit.o: $(HAL_DIR)\pit.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\power.o: $(HAL_DIR)\power.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(HAL_LBA): $(HAL_OBJS) $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20000 -Wl,-e,_hal_init $(HAL_OBJS) -o $(OBJ_DIR)\hal.exe
	$(PE2AKRYL) $(OBJ_DIR)\hal.exe $@ 4


$(OBJ_DIR)\bootdisp.o: Akrylkernel\BootDisplay\bootdisp.c Akrylkernel\BootDisplay\bootdisp.h Akrylkernel\BootDisplay\bootfont.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BOOTDISP_LBA): $(OBJ_DIR)\bootdisp.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x00034000 -Wl,-e,_bootdisp_main $(OBJ_DIR)\bootdisp.o -o $(OBJ_DIR)\bootdisp.exe
	$(PE2AKRYL) $(OBJ_DIR)\bootdisp.exe $@ 2

# 5. Системная библиотека AKRNLIB.LBA (0x18000000, Тип 4)
$(OBJ_DIR)\akrnlib.o: $(KERNEL_DIR)\akrnlib.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(AKRNLIB_LBA): $(OBJ_DIR)\akrnlib.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x18000000 -Wl,-e,_lib_init $(OBJ_DIR)\akrnlib.o -o $(OBJ_DIR)\akrnlib.exe
	$(PE2AKRYL) $(OBJ_DIR)\akrnlib.exe $@ 4

# 6. Обязательные драйверы (0x30000, 0x40000, 0x48000, Тип 2)
$(OBJ_DIR)\fat32.o: $(DRV_DIR)\fat32.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(FAT32_ADR): $(OBJ_DIR)\fat32.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30000 -Wl,-e,_driver_main $(OBJ_DIR)\fat32.o -o $(OBJ_DIR)\fat32.exe
	$(PE2AKRYL) $(OBJ_DIR)\fat32.exe $@ 2

$(OBJ_DIR)\keyboard.o: $(DRV_DIR)\keyboard.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\mouse.o: $(DRV_DIR)\mouse.c $(DRV_DIR)\mouse.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(MOUSE_ADR): $(OBJ_DIR)\mouse.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20240000 -Wl,-e,_driver_main $(OBJ_DIR)\mouse.o -o $(OBJ_DIR)\mouse.exe
	$(PE2AKRYL) $(OBJ_DIR)\mouse.exe $@ 2

$(KEYBOARD_ADR): $(OBJ_DIR)\keyboard.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20200000 -Wl,-e,_driver_main $(OBJ_DIR)\keyboard.o -o $(OBJ_DIR)\keyboard.exe
	$(PE2AKRYL) $(OBJ_DIR)\keyboard.exe $@ 2

$(OBJ_DIR)\ata.o: $(DRV_DIR)\ata.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(ATA_ADR): $(OBJ_DIR)\ata.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x48000 -Wl,-e,_driver_main $(OBJ_DIR)\ata.o -o $(OBJ_DIR)\ata.exe
	$(PE2AKRYL) $(OBJ_DIR)\ata.exe $@ 2

# 7. Расширенные драйверы в виртуальных слотах (0x20000000+, Тип 2)
$(OBJ_DIR)\time.o: $(DRV_DIR)\time.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(TIME_ADR): $(OBJ_DIR)\time.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20000000 -Wl,-e,_driver_main $(OBJ_DIR)\time.o -o $(OBJ_DIR)\time.exe
	$(PE2AKRYL) $(OBJ_DIR)\time.exe $@ 2

$(OBJ_DIR)\cpuid.o: $(DRV_DIR)\cpuid.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(CPUID_ADR): $(OBJ_DIR)\cpuid.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20040000 -Wl,-e,_driver_main $(OBJ_DIR)\cpuid.o -o $(OBJ_DIR)\cpuid.exe
	$(PE2AKRYL) $(OBJ_DIR)\cpuid.exe $@ 2

$(OBJ_DIR)\pci.o: $(DRV_DIR)\pci.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(PCI_ADR): $(OBJ_DIR)\pci.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20080000 -Wl,-e,_driver_main $(OBJ_DIR)\pci.o -o $(OBJ_DIR)\pci.exe
	$(PE2AKRYL) $(OBJ_DIR)\pci.exe $@ 2

$(OBJ_DIR)\acpi.o: $(DRV_DIR)\acpi.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(ACPI_ADR): $(OBJ_DIR)\acpi.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x200C0000 -Wl,-e,_driver_main $(OBJ_DIR)\acpi.o -o $(OBJ_DIR)\acpi.exe
	$(PE2AKRYL) $(OBJ_DIR)\acpi.exe $@ 2

$(OBJ_DIR)\sata.o: $(DRV_DIR)\sata.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SATA_ADR): $(OBJ_DIR)\sata.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x38000 -Wl,-e,_driver_main $(OBJ_DIR)\sata.o -o $(OBJ_DIR)\sata.exe
	$(PE2AKRYL) $(OBJ_DIR)\sata.exe $@ 2

$(OBJ_DIR)\ramdisk.o: $(DRV_DIR)\ramdisk.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(RAMDISK_ADR): $(OBJ_DIR)\ramdisk.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20140000 -Wl,-e,_driver_main $(OBJ_DIR)\ramdisk.o -o $(OBJ_DIR)\ramdisk.exe
	$(PE2AKRYL) $(OBJ_DIR)\ramdisk.exe $@ 2

$(OBJ_DIR)\speaker.o: $(DRV_DIR)\speaker.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SPEAKER_ADR): $(OBJ_DIR)\speaker.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20180000 -Wl,-e,_driver_main $(OBJ_DIR)\speaker.o -o $(OBJ_DIR)\speaker.exe
	$(PE2AKRYL) $(OBJ_DIR)\speaker.exe $@ 2

$(OBJ_DIR)\simpdisp.o: $(DRV_DIR)\SimpleDisplay\simpdisp.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SIMPDISP_ADR): $(OBJ_DIR)\simpdisp.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x201C0000 -Wl,-e,_driver_main $(OBJ_DIR)\simpdisp.o -o $(OBJ_DIR)\simpdisp.exe
	$(PE2AKRYL) $(OBJ_DIR)\simpdisp.exe $@ 2

$(OBJ_DIR)\vesadisp.o: $(DRV_DIR)\VesaDisplay\vesadisp.c $(DRV_DIR)\VesaDisplay\vesadisp.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(VESADISP_ADR): $(OBJ_DIR)\vesadisp.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x201C0000 -Wl,-e,_driver_main $(OBJ_DIR)\vesadisp.o -o $(OBJ_DIR)\vesadisp.exe
	$(PE2AKRYL) $(OBJ_DIR)\vesadisp.exe $@ 2

$(OBJ_DIR)\usb_ehci.o: $(DRV_DIR)\usb_ehci.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(USB_EHCI_ADR): $(OBJ_DIR)\usb_ehci.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x4C000 -Wl,-e,_driver_main $(OBJ_DIR)\usb_ehci.o -o $(OBJ_DIR)\usb_ehci.exe
	$(PE2AKRYL) $(OBJ_DIR)\usb_ehci.exe $@ 2

# 8. Менеджер сессий SESMGR.KRN (0x1C000000, Тип 1)
$(OBJ_DIR)\sesmgr.o: $(KERNEL_DIR)\sesmgr.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SESMGR_KRN): $(OBJ_DIR)\sesmgr.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x1C000000 -Wl,-e,_sesmgr_main $(OBJ_DIR)\sesmgr.o -o $(OBJ_DIR)\sesmgr.exe
	$(PE2AKRYL) $(OBJ_DIR)\sesmgr.exe $@ 1

# 9. Системная консоль SHELL.PRG (0x40000000, Тип 3)
$(OBJ_DIR)\shell.o: $(KERNEL_DIR)\nativeshell\shell.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SHELL_PRG): $(OBJ_DIR)\shell.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_shell_main $(OBJ_DIR)\shell.o -o $(OBJ_DIR)\shell.exe
	$(PE2AKRYL) $(OBJ_DIR)\shell.exe $@ 3

# Системная GUI-консоль COMMAND.PRG (0x40000000, Тип 3)
$(OBJ_DIR)\command.o: $(KERNEL_DIR)\Command.c $(KERNEL_DIR)\Command.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(COMMAND_PRG): $(OBJ_DIR)\command.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\command.o -o $(OBJ_DIR)\command.exe
	$(PE2AKRYL) $(OBJ_DIR)\command.exe $@ 3

# 10. Внешние программы (0x40000000, Тип 3)
$(OBJ_DIR)\calc.o: $(PROG_DIR)\calc.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(CALC_PRG): $(OBJ_DIR)\calc.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\calc.o -o $(OBJ_DIR)\calc.exe
	$(PE2AKRYL) $(OBJ_DIR)\calc.exe $@ 3


$(OBJ_DIR)\aielib.o: InterfaceEngine\aielib.c InterfaceEngine\aielib.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

SYSRES_BMPS = SystemResources\Icons\akr.bmp SystemResources\Icons\dsk.bmp \
              SystemResources\Icons\file.bmp SystemResources\Icons\hdd.bmp \
              SystemResources\Icons\lba.bmp SystemResources\Icons\lgo.bmp \
              SystemResources\Icons\prg.bmp SystemResources\Icons\text.bmp \
              SystemResources\Icons\uni.bmp SystemResources\Dialog\stp.bmp \
              SystemResources\Dialog\wht.bmp SystemResources\Dialog\wrn.bmp \
              SystemResources\Cursor\cursor.bmp SystemResources\Cursor\click.bmp \
              SystemResources\Cursor\wait.bmp

$(OBJ_DIR)\sysres.o: SystemResources\sysres.c SystemResources\sysres.h $(SYSRES_BMPS) | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SYSRES_LBA): $(OBJ_DIR)\sysres.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30100000 -Wl,-e,_lib_init $(OBJ_DIR)\sysres.o -o $(OBJ_DIR)\sysres.exe
	$(PE2AKRYL) $(OBJ_DIR)\sysres.exe $@ 2

$(AIELIB_LBA): $(OBJ_DIR)\aielib.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30000000 -Wl,-e,_lib_init $(OBJ_DIR)\aielib.o -o $(OBJ_DIR)\aielib.exe
	$(PE2AKRYL) $(OBJ_DIR)\aielib.exe $@ 2

AIECON_OBJS = $(OBJ_DIR)\aiecon.o $(OBJ_DIR)\openfiler.o $(OBJ_DIR)\dialog.o $(OBJ_DIR)\colorchoose.o $(OBJ_DIR)\hlprdme.o $(OBJ_DIR)\version.o

$(OBJ_DIR)\aiecon.o: InterfaceEngine\aiecon.c InterfaceEngine\aiecon.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\openfiler.o: InterfaceEngine\openfiler.c InterfaceEngine\openfiler.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\dialog.o: InterfaceEngine\dialog.c InterfaceEngine\dialog.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\colorchoose.o: InterfaceEngine\colorchoose.c InterfaceEngine\colorchoose.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\hlprdme.o: InterfaceEngine\hlprdme.c InterfaceEngine\hlprdme.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\version.o: InterfaceEngine\version.c InterfaceEngine\version.h Akrylkernel\akrylver.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(AIECON_LBA): $(AIECON_OBJS) $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30200000 -Wl,-e,_lib_init $(AIECON_OBJS) -o $(OBJ_DIR)\aiecon.exe
	$(PE2AKRYL) $(OBJ_DIR)\aiecon.exe $@ 2

$(OBJ_DIR)\runlba.o: InterfaceEngine\runlba.c InterfaceEngine\aiecon.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(RUNLBA_PRG): $(OBJ_DIR)\runlba.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\runlba.o -o $(OBJ_DIR)\runlba.exe
	$(PE2AKRYL) $(OBJ_DIR)\runlba.exe $@ 3

$(OBJ_DIR)\setosui.o: Programs\SettingsOS\setosui.c Programs\SettingsOS\setosui.h InterfaceEngine\aieapi.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SETOSUI_LBA): $(OBJ_DIR)\setosui.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30300000 -Wl,-e,_lib_init $(OBJ_DIR)\setosui.o -o $(OBJ_DIR)\setosui.exe
	$(PE2AKRYL) $(OBJ_DIR)\setosui.exe $@ 2

$(OBJ_DIR)\userset.o: Programs\SettingsOS\userset\userset.c Programs\SettingsOS\setosui.h Programs\LogonService\logaklib.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(USERSET_SET): $(OBJ_DIR)\userset.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30500000 -Wl,-e,_lib_init $(OBJ_DIR)\userset.o -o $(OBJ_DIR)\userset.exe
	$(PE2AKRYL) $(OBJ_DIR)\userset.exe $@ 2

$(OBJ_DIR)\aiernd.o: InterfaceEngine\aiernd.c InterfaceEngine\aiernd.h InterfaceEngine\aieapi.h InterfaceEngine\guifnt.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\aieinp.o: InterfaceEngine\aieinp.c InterfaceEngine\aieinp.h InterfaceEngine\aieapi.h InterfaceEngine\aievnt.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(AIESRV_PRG): $(OBJ_DIR)\aiesrv.o $(OBJ_DIR)\aiernd.o $(OBJ_DIR)\aievnt.o $(OBJ_DIR)\aieinp.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_aiesrv_run $(OBJ_DIR)\aiesrv.o $(OBJ_DIR)\aiernd.o $(OBJ_DIR)\aievnt.o $(OBJ_DIR)\aieinp.o -o $(OBJ_DIR)\aiesrv.exe
	$(PE2AKRYL) $(OBJ_DIR)\aiesrv.exe $@ 3

KRNAGUI_OBJS = $(OBJ_DIR)\krnagui.o $(OBJ_DIR)\krnarnd.o $(OBJ_DIR)\krnaevn.o

$(OBJ_DIR)\krnagui.o: Akrylkernel\AieKernel\krnagui.c Akrylkernel\AieKernel\krnagui.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\krnarnd.o: Akrylkernel\AieKernel\krnarnd.c Akrylkernel\AieKernel\krnarnd.h Akrylkernel\AieKernel\krnagui.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\krnaevn.o: Akrylkernel\AieKernel\krnaevn.c Akrylkernel\AieKernel\krnaevn.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(KRNAGUI_ADR): $(OBJ_DIR)\krnagui.o $(OBJ_DIR)\krnarnd.o $(OBJ_DIR)\krnaevn.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20200000 -Wl,-e,_driver_main $(OBJ_DIR)\krnagui.o $(OBJ_DIR)\krnarnd.o $(OBJ_DIR)\krnaevn.o -o $(OBJ_DIR)\krnagui.exe
	$(PE2AKRYL) $(OBJ_DIR)\krnagui.exe $@ 2

$(OBJ_DIR)\krnahst.o: Akrylkernel\AieKernel\krnahst.c Akrylkernel\systable.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(KRNAHST_KRN): $(OBJ_DIR)\krnahst.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x20300000 -Wl,-e,_driver_main $(OBJ_DIR)\krnahst.o -o $(OBJ_DIR)\krnahst.exe
	$(PE2AKRYL) $(OBJ_DIR)\krnahst.exe $@ 2

$(OBJ_DIR)\aiesrv.o: InterfaceEngine\aiesrv.c InterfaceEngine\aiernd.h InterfaceEngine\aievnt.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\aievnt.o: InterfaceEngine\aievnt.c InterfaceEngine\aievnt.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\startgui.o: Programs\StartGui.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\hello.o: Programs\hello.c InterfaceEngine\aieapi.h InterfaceEngine\aielib.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Утилита запуска GUI из консоли STARTGUI.PRG
$(STARTGUI_PRG): $(OBJ_DIR)\startgui.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\startgui.o -o $(OBJ_DIR)\startgui.exe
	$(PE2AKRYL) $(OBJ_DIR)\startgui.exe $@ 3

# Прикладная программа HELLO.PRG
$(HELLO_PRG): $(OBJ_DIR)\hello.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\hello.o -o $(OBJ_DIR)\hello.exe
	$(PE2AKRYL) $(OBJ_DIR)\hello.exe $@ 3

$(OBJ_DIR)\adpleng.o: $(PROG_DIR)\AudioPlayer\adpleng.c $(PROG_DIR)\AudioPlayer\adpleng.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)\adiopler.o: $(PROG_DIR)\AudioPlayer\Adiopler.c $(PROG_DIR)\AudioPlayer\Adiopler.h $(PROG_DIR)\AudioPlayer\adpleng.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(ADIOPLER_PRG): $(OBJ_DIR)\adiopler.o $(OBJ_DIR)\adpleng.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\adiopler.o $(OBJ_DIR)\adpleng.o -o $(OBJ_DIR)\adiopler.exe
	$(PE2AKRYL) $(OBJ_DIR)\adiopler.exe $@ 3

$(OBJ_DIR)\desktop.o: $(PROG_DIR)\Desktop\desktop.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(DESKTOP_PRG): $(OBJ_DIR)\desktop.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\desktop.o -o $(OBJ_DIR)\desktop.exe
	$(PE2AKRYL) $(OBJ_DIR)\desktop.exe $@ 3

$(OBJ_DIR)\filemgr.o: $(PROG_DIR)\FileManager\filemgr.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(FILEMGR_PRG): $(OBJ_DIR)\filemgr.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\filemgr.o -o $(OBJ_DIR)\filemgr.exe
	$(PE2AKRYL) $(OBJ_DIR)\filemgr.exe $@ 3

$(OBJ_DIR)\imgview.o: $(PROG_DIR)\ImageViewer\imgview.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(IMGVIEW_PRG): $(OBJ_DIR)\imgview.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\imgview.o -o $(OBJ_DIR)\imgview.exe
	$(PE2AKRYL) $(OBJ_DIR)\imgview.exe $@ 3

$(OBJ_DIR)\logaklib.o: $(PROG_DIR)\logonService\logaklib.c $(PROG_DIR)\logonService\logaklib.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LOGAKLIB_LBA): $(OBJ_DIR)\logaklib.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30400000 -Wl,-e,_lib_init $(OBJ_DIR)\logaklib.o -o $(OBJ_DIR)\logaklib.exe
	$(PE2AKRYL) $(OBJ_DIR)\logaklib.exe $@ 2

$(OBJ_DIR)\logonsrv.o: $(PROG_DIR)\logonService\logonsrv.c $(PROG_DIR)\logonService\logaklib.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LOGONSRV_PRG): $(OBJ_DIR)\logonsrv.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\logonsrv.o -o $(OBJ_DIR)\logonsrv.exe
	$(PE2AKRYL) $(OBJ_DIR)\logonsrv.exe $@ 3

$(OBJ_DIR)\pnteng.o: Programs\Paint\pnteng.c Programs\Paint\pnteng.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(PNTENG_LBA): $(OBJ_DIR)\pnteng.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30300000 -Wl,-e,_lib_init $(OBJ_DIR)\pnteng.o -o $(OBJ_DIR)\pnteng.exe
	$(PE2AKRYL) $(OBJ_DIR)\pnteng.exe $@ 2

$(OBJ_DIR)\paint.o: $(PROG_DIR)\Paint\paint.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(PAINT_PRG): $(OBJ_DIR)\paint.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\paint.o -o $(OBJ_DIR)\paint.exe
	$(PE2AKRYL) $(OBJ_DIR)\paint.exe $@ 3

$(OBJ_DIR)\sysinfo.o: $(PROG_DIR)\SettingsOS\Sysinfo\sysinfo.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(SYSINFO_SET): $(OBJ_DIR)\sysinfo.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x30500000 -Wl,-e,_lib_init $(OBJ_DIR)\sysinfo.o -o $(OBJ_DIR)\sysinfo.exe
	$(PE2AKRYL) $(OBJ_DIR)\sysinfo.exe $@ 2

$(OBJ_DIR)\taskman.o: $(PROG_DIR)\TaskManager\taskman.c $(PROG_DIR)\TaskManager\taskman.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(TASKMAN_PRG): $(OBJ_DIR)\taskman.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\taskman.o -o $(OBJ_DIR)\taskman.exe
	$(PE2AKRYL) $(OBJ_DIR)\taskman.exe $@ 3

$(OBJ_DIR)\notepad.o: $(PROG_DIR)\Notepad.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(NOTEPAD_PRG): $(OBJ_DIR)\notepad.o $(PE2AKRYL)
	$(CC) $(LDFLAGS) -Wl,--image-base,0x40000000 -Wl,-e,_prog_main $(OBJ_DIR)\notepad.o -o $(OBJ_DIR)\notepad.exe
	$(PE2AKRYL) $(OBJ_DIR)\notepad.exe $@ 3

# 11. Сборка образов дисков (.img, .vdi, .vmdk)
$(OS_IMAGE): $(MBR_BIN) $(VBR_BIN) $(AKRLDR_BIN) $(BOOTIA32_EFI) $(KERNEL_KRN) $(SESMGR_KRN) $(HAL_LBA) $(AKRNLIB_LBA) $(ALL_DRIVERS) $(ALL_PROGS) $(MKIMAGE) $(MKIMAGEUEFI)
	$(MKIMAGE)
	$(MKIMAGEUEFI)
	@if exist $(VDI_DISK) del /q $(VDI_DISK)
	@if exist $(VMDK_DISK) del /q $(VMDK_DISK)
	@if exist build\AkrylOS_UEFI.vmdk del /q build\AkrylOS_UEFI.vmdk
	$(QEMU_IMG) convert -f raw -O vdi $(OS_IMAGE) $(VDI_DISK)
	$(QEMU_IMG) convert -f raw -O vmdk $(OS_IMAGE) $(VMDK_DISK)
	$(QEMU_IMG) convert -f raw -O vmdk build\AkrylOS_UEFI.img build\AkrylOS_UEFI.vmdk

Debug: all
Release: all

clean:
	@if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)

.PHONY: all Debug Release clean

clean:
	if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)

cleanDebug: clean

cleanRelease: clean
