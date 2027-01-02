[BITS 16]
[ORG 0x1000]

; ===========================================================================
; Bootloader memory map (before VMM starts)
; ===========================================================================
BOOT_INFO_ADDR   equ 0x0500     ; Structure BootInfo for kernel
E820_BUFFER_ADDR equ 0x0900     ; E820 memory card
DIR_SECTOR_BUF   equ 0x8000     ; Buffer sector catalog (512 byte)
FAT_SECTOR_BUF   equ 0x8200     ; Buffer sector FAT32 (512 byte)

HAL_LOAD_SEG     equ 0x2000     ; 0x00020000: HAL.LBA
FAT32_LOAD_SEG   equ 0x3000     ; 0x00030000: FAT32.ADR
ATA_LOAD_SEG     equ 0x4800     ; 0x00048000: ATA.ADR
TEMP_KRN_SEG     equ 0x5000     ; 0x00050000: Буфер загрузки ядра (до 256 КБ)

KERNEL_PHYS_ADDR equ 0x00100000 ; 0x00100000 (1 МБ): Финальный адрес ядра

; ===========================================================================
; 1. Entry point from VBR (DL = drive, EAX = data_start, ECX = fat_start)
; ===========================================================================
start_akrldr:
    cli
    xor bx, bx
    mov ds, bx
    mov es, bx
    mov ss, bx
    mov sp, 0x7C00
    sti

    mov [drive_num], dl
    mov [data_start], eax
    mov [fat_start], ecx

    ; Clearing the screen (80x25 text)

    call init_progress

    ; 1. Turn on the A20 and assemble the E820 memory card
    call enable_a20
    call detect_memory_e820

    ; 2. Search for the AKRYLOS directory in the root cluster (2)
    mov eax, 2
    mov si, dir_akrylos
    call find_dir_entry
    jc .err_no_dir
    mov [akrylos_clus], eax
    call step_progress

    ; 3. Load AKRYLOS.KRN into temporary buffer 0x50000
    mov eax, [akrylos_clus]
    mov si, file_kernel
    mov word [target_seg], TEMP_KRN_SEG
    call load_file_to_low_mem
    jc .err_no_krn
    mov eax, [last_file_size]
    mov [kernel_size], eax
    call step_progress

   ; 4. Load HAL.LBA at 0x20000
    mov eax, [akrylos_clus]
    mov si, file_hal
    mov word [target_seg], HAL_LOAD_SEG
    call load_file_to_low_mem
    call step_progress

    ; 4.1. Loading BOOTDISP.LBA at 0x34000
    mov eax, [akrylos_clus]
    mov si, file_bootdisp
    mov word [target_seg], 0x3400
    call load_file_to_low_mem
    call step_progress

    ; 5. Find the DRIVERS subdirectory and load the basic drivers
    mov eax, [akrylos_clus]
    mov si, dir_drivers
    call find_dir_entry
    jc .modules_ready
    mov [drivers_clus], eax

    mov eax, [drivers_clus]
    mov si, file_fat32
    mov word [target_seg], FAT32_LOAD_SEG
    call load_file_to_low_mem
    call step_progress

    mov eax, [drivers_clus]
    mov si, file_ata
    mov word [target_seg], ATA_LOAD_SEG
    call load_file_to_low_mem
    call step_progress

    mov eax, [drivers_clus]
    mov si, file_sata
    mov word [target_seg], 0x3800
    call load_file_to_low_mem
    call step_progress

    mov eax, [drivers_clus]
    mov si, file_usb_ehci
    mov word [target_seg], 0x4C00
    call load_file_to_low_mem
    call step_progress

        ; 6. Preloading C:\AKRYLOS\CONFIG\BOOTDISP.CFG в 0x3C00:0000 (0x0003C000)
    mov eax, [akrylos_clus]
    mov si, dir_config
    call find_dir_entry
    jc .cfg_done

    mov si, file_bootdisp_cfg
    mov word [target_seg], 0x3C00
    call load_file_to_low_mem
    jc .cfg_done

    ; Put a zero terminator at the end of the file at [last_file_size]
    push es
    mov ax, 0x3C00
    mov es, ax
    mov bx, [last_file_size]
    cmp bx, 511
    jbe .put_zero
    mov bx, 511
.put_zero:
    mov byte [es:bx], 0
    pop es
.cfg_done:

.modules_ready:
    call write_boot_info

    ; 6. Switch to 32-bit Protected Mode
    cli
    o32 lgdt [gdt_desc]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp dword 0x08:pm_entry

.err_no_dir:
    mov si, msg_err_dir
    jmp .halt_err
.err_no_krn:
    mov si, msg_err_krn
.halt_err:
    call print_str
    cli
    hlt
    jmp $

; ===========================================================================
; 2. Assembling the BIOS E820 memory card
; ===========================================================================
detect_memory_e820:
    push ds
    push es

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov di, E820_BUFFER_ADDR

    xor ebx, ebx
    xor bp, bp
    mov edx, 0x534D4150
    mov eax, 0xE820
    mov dword [es:di + 20], 1
    mov ecx, 24
    int 0x15
    jc .done
    cmp eax, 0x534D4150
    jne .done
    test ebx, ebx
    je .done
    jmp .validate

.next:
    mov eax, 0xE820
    mov edx, 0x534D4150
    mov dword [es:di + 20], 1
    mov ecx, 24
    int 0x15
    jc .done

.validate:
    jcxz .skip
    mov ecx, [es:di + 8]
    or ecx, [es:di + 12]
    jz .skip
    inc bp
    add di, 24

.skip:
    test ebx, ebx
    jne .next

.done:
    pop es
    pop ds
    mov [e820_count], bp
    ret

; ===========================================================================
; 3. Search and load files from FAT32
; ===========================================================================
find_dir_entry:
    xor bx, bx
    mov ds, bx
    mov [search_clus], eax
    mov [search_name], si

.sector_loop:
    mov eax, [search_clus]
    cmp eax, 0x0FFFFFF8
    jae .not_found

    sub eax, 2
    add eax, [data_start]
    xor bx, bx
    mov es, bx
    mov bx, DIR_SECTOR_BUF
    call read_sector_lba
    jc .not_found

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov di, DIR_SECTOR_BUF
    mov cx, 16

.entry_loop:
    cmp byte [di], 0x00
    je .not_found
    cmp byte [di], 0xE5
    je .next_entry

    push cx
    push di
    mov si, [search_name]
    mov cx, 11
    repe cmpsb
    pop di
    pop cx
    je .found

.next_entry:
    add di, 32
    loop .entry_loop

    mov eax, [search_clus]
    call get_next_cluster
    mov [search_clus], eax
    jmp .sector_loop

.found:
    mov eax, [di + 28]
    mov [last_file_size], eax
    mov ax, [di + 20]
    shl eax, 16
    mov ax, [di + 26]
    clc
    ret

.not_found:
    stc
    ret

load_file_to_low_mem:
    mov dx, [target_seg]
    mov es, dx
    mov dword [es:0], 0

    call find_dir_entry
    jc .fail
    mov [curr_clus], eax

    mov ax, [target_seg]
    mov es, ax
    xor bx, bx

.load_loop:
    mov eax, [curr_clus]
    cmp eax, 0x0FFFFFF8
    jae .ok

    sub eax, 2
    add eax, [data_start]
    push bx
    call read_sector_lba
    pop bx
    jc .fail

    add bx, 512
    jnc .same_seg
    mov dx, es
    add dx, 0x1000
    mov es, dx
.same_seg:
    mov eax, [curr_clus]
    call get_next_cluster
    mov [curr_clus], eax
    jmp .load_loop

.ok:
    clc
    ret
.fail:
    stc
    ret

get_next_cluster:
    push es
    push bx
    xor bx, bx
    mov ds, bx

    shl eax, 2
    mov edx, eax
    shr eax, 9
    add eax, [fat_start]
    and edx, 511
    push edx

    mov es, bx
    mov bx, FAT_SECTOR_BUF
    call read_sector_lba

    pop edx
    xor ax, ax
    mov ds, ax
    mov si, FAT_SECTOR_BUF
    add si, dx
    mov eax, [si]
    and eax, 0x0FFFFFFF

    pop bx
    pop es
    ret

read_sector_lba:
    push ds
    xor cx, cx
    mov ds, cx
    mov dword [dap_lba], eax
    mov dword [dap_lba + 4], 0
    mov [dap_off], bx
    mov [dap_seg], es

    mov si, dap
    mov ah, 0x42
    mov dl, [drive_num]
    int 0x13
    pop ds
    ret

enable_a20:
    ; 1. BIOS Method INT 0x15
    mov ax, 0x2401
    int 0x15

    ; 2. Fast A20 method (port 0x92)
    in al, 0x92
    test al, 2
    jnz .kbc_a20
    or al, 2
    and al, 0xFE
    out 0x92, al

.kbc_a20:
    ; 3. Classic method via 8042 keyboard controller (works everywhere)
    cli
    call .wait_input
    mov al, 0xAD            ; Turn off the keyboard
    out 0x64, al

    call .wait_input
    mov al, 0xD0            ; Reading the output port
    out 0x64, al

    call .wait_output
    in al, 0x60
    push eax

    call .wait_input
    mov al, 0xD1            ; We write the output port
    out 0x64, al

    call .wait_input
    pop eax
    or al, 2                ; Set bit A20 (bit 1)
    out 0x60, al

    call .wait_input
    mov al, 0xAE            ; Turn the keyboard back on
    out 0x64, al

    call .wait_input
    sti
    ret

.wait_input:
    in al, 0x64
    test al, 2
    jnz .wait_input
    ret

.wait_output:
    in al, 0x64
    test al, 1
    jz .wait_output
    ret

write_boot_info:
    xor ax, ax
    mov ds, ax
    mov di, BOOT_INFO_ADDR
    mov dword [di + 0], 0x4F4B5241  ; "AKRO"
    movzx eax, byte [drive_num]
    mov [di + 4], eax
    mov eax, [data_start]
    mov [di + 8], eax
    mov eax, [fat_start]
    mov [di + 12], eax
    mov eax, [kernel_size]
    mov [di + 16], eax
    mov dword [di + 20], 1
    movzx eax, word [e820_count]
    mov [di + 24], eax
    mov dword [di + 28], E820_BUFFER_ADDR
    ret

    ; ============================================================================
; Progress bar before entering AKRYLOS.KRN (80x25 text mode, 0xB800)
; ============================================================================
init_progress:
    push ax
    push cx
    push di
    push es

    ; Clear the 80x25 screen directly via 0xB800 (without touching BIOS int 0x10!)
    mov ax, 0xB800
    mov es, ax
    xor di, di
    mov cx, 80 * 25
    mov ax, 0x0720
    rep stosw

    ; Draw a gray stripe 72 characters long (line 21, column 4)
    mov di, (21 * 80 + 4) * 2
    mov [prog_pos], di
    mov cx, 72
    mov ax, 0x07B0
    rep stosw

    pop es
    pop di
    pop cx
    pop ax
    ret

step_progress:
    push ax
    push cx
    push di
    push es

    mov ax, 0xB800
    mov es, ax
    mov di, [prog_pos]
    mov cx, 9               ; 8 steps * 9 characters = 72 (exactly to the end)
    mov ax, 0x0FDB          ; Bright white block (already loaded)
    rep stosw
    mov [prog_pos], di

    pop es
    pop di
    pop cx
    pop ax
    ret

print_str:
    xor ax, ax
    mov ds, ax
.loop:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    int 0x10
    jmp .loop
.done:
    ret

; ===========================================================================
; 4. GDT and entering 32-bit Protected Mode
; ===========================================================================
align 8
gdt_start:
    dq 0x0000000000000000           ; 0x00: Null
    dq 0x00CF9A000000FFFF           ; 0x08: Code 4GB
    dq 0x00CF92000000FFFF           ; 0x10: Data 4GB
gdt_end:

gdt_desc:
    dw gdt_end - gdt_start - 1
    dd gdt_start

[BITS 32]
pm_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000

    ; Force-enable line A20 via port 0x92
    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al

    ; Checking the "AKRN" signature at address 0x00050000
    cmp dword [0x00050000], 0x4E524B41
    jne .bad_buf

    ; Start the kernel directly from 0x00050000
    push dword BOOT_INFO_ADDR
    mov eax, [0x00050004]
    add eax, 0x00050000
    call eax
    jmp $


push dword BOOT_INFO_ADDR
mov eax, [0x00050004]
add eax, 0x00050000
call eax
    jmp $

.bad_buf:
    mov word [0xB8000], 0x4F42      ; Red 'B' - signature not found at 0x50000 (file read error)
    cli
    hlt

.bad_sig:
    mov word [0xB8000], 0x4F53      ; Red 'S' — was at 0x50000, but was not copied to 0x100000 (error A20 or kernel_size)
    cli
    hlt

; ===========================================================================
; 5. Data and file names
; ===========================================================================
align 4
dap:
    db 0x10, 0
    dw 1
dap_off: dw 0
dap_seg: dw 0
dap_lba: dq 0

drive_num       db 0
fat_start       dd 0
data_start      dd 0
akrylos_clus    dd 0
drivers_clus    dd 0
search_clus     dd 0
search_name     dw 0
target_seg      dw 0
curr_clus       dd 0
last_file_size  dd 0
kernel_size     dd 0
e820_count      dw 0
prog_pos        dw 0

dir_akrylos     db "AKRYLOS    "
dir_drivers     db "DRIVERS    "
file_kernel     db "AKRYLOS KRN"
file_hal        db "HAL     LBA"
file_bootdisp   db 'BOOTDISPLBA'
file_fat32      db "FAT32   ADR"
file_ata        db "ATA     ADR"
file_sata       db "SATA    ADR"
file_usb_ehci   db "USB_EHCIADR"
dir_config        db 'CONFIG     '
file_bootdisp_cfg db 'BOOTDISPCFG'

msg_err_dir     db "Error: AKRYLOS folder not found!", 0
msg_err_krn     db "Error: AKRYLOS.KRN not found!", 0
