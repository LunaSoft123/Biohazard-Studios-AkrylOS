[BITS 16]
[ORG 0x1000]

KERNEL_LOAD_SEG equ 0x1000
BOOT_INFO_ADDR  equ 0x0500

start_akrldr:
    mov [drive_num], dl
    mov [data_start], eax
    mov [fat_start], ecx

menu_loop:
    mov ax, 0x0003
    int 0x10

    mov si, msg_banner
    call print_str

.wait_key:
    xor ah, ah
    int 0x16

    cmp al, '1'
    je load_akrylos

    cmp al, '2'
    je reboot_pc

    jmp .wait_key

reboot_pc:
    mov si, msg_reboot
    call print_str
    int 0x19

load_akrylos:
    mov si, msg_searching
    call print_str

    mov eax, [data_start]
    xor bx, bx
    mov es, bx
    mov bx, 0x8000
    call read_sector_lba

    mov di, 0x8000
    mov cx, 16
.find_dir:
    push cx
    push di
    mov si, dir_akrylos
    mov cx, 11
    repe cmpsb
    pop di
    pop cx
    je .dir_found
    add di, 32
    loop .find_dir

    jmp .not_found_err

.dir_found:
    mov ax, [di + 20]
    shl eax, 16
    mov ax, [di + 26]

    sub eax, 2
    add eax, [data_start]
    xor bx, bx
    mov es, bx
    mov bx, 0x8000
    call read_sector_lba

    mov di, 0x8000
    mov cx, 16
.find_kernel:
    push cx
    push di
    mov si, kernel_filename
    mov cx, 11
    repe cmpsb
    pop di
    pop cx
    je .kernel_found
    add di, 32
    loop .find_kernel

.not_found_err:
    mov si, msg_no_kernel
    call print_str
    xor ah, ah
    int 0x16
    jmp menu_loop

.kernel_found:
    mov ax, [di + 20]
    shl eax, 16
    mov ax, [di + 26]
    mov [current_cluster], eax

    mov eax, [di + 28]
    mov [kernel_size], eax

    mov ax, KERNEL_LOAD_SEG
    mov es, ax
    xor bx, bx

.cluster_loop:
    mov eax, [current_cluster]
    cmp eax, 0x0FFFFFF8
    jae .load_complete

    sub eax, 2
    add eax, [data_start]

    push bx
    call read_sector_lba
    pop bx

    add bx, 512
    jnc .no_seg_wrap
    mov dx, es
    add dx, 0x1000
    mov es, dx
.no_seg_wrap:

    call get_next_fat_cluster
    mov [current_cluster], eax
    jmp .cluster_loop

.load_complete:
    xor ax, ax
    mov es, ax

    mov ax, KERNEL_LOAD_SEG
    mov fs, ax
    cmp dword [fs:0], 0x4E524B41
    jne .invalid_kernel

    mov si, msg_ok
    call print_str

    call enable_a20
    call save_boot_info

    cli
    lgdt [gdt_desc]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:protected_mode_entry

.invalid_kernel:
    mov si, msg_bad_sig
    call print_str
    xor ah, ah
    int 0x16
    jmp menu_loop

get_next_fat_cluster:
    push es
    push bx

    mov eax, [current_cluster]
    shl eax, 2
    mov edx, eax
    shr eax, 9
    add eax, [fat_start]

    and edx, 511
    push edx

    xor bx, bx
    mov es, bx
    mov bx, 0x8200
    call read_sector_lba

    pop edx
    mov si, 0x8200
    add si, dx
    mov eax, [si]
    and eax, 0x0FFFFFFF

    pop bx
    pop es
    ret

enable_a20:
    in al, 0x92
    test al, 2
    jnz .a20_done
    or al, 2
    and al, 0xFE
    out 0x92, al
.a20_done:
    ret

save_boot_info:
    mov di, BOOT_INFO_ADDR
    mov dword [di + 0], 0x4F4B5241
    movzx eax, byte [drive_num]
    mov [di + 4], eax
    mov eax, [data_start]
    mov [di + 8], eax
    mov eax, [fat_start]
    mov [di + 12], eax
    mov eax, [kernel_size]
    mov [di + 16], eax
    ret

read_sector_lba:
    mov [dap_lba], eax
    mov [dap_off], bx
    mov [dap_seg], es

    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [drive_num]
    int 0x13

    mov si, dap
    mov ah, 0x42
    mov dl, [drive_num]
    int 0x13
    ret

print_str:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    int 0x10
    jmp print_str
.done:
    ret

align 8
gdt_start:
    dq 0x0000000000000000
    dq 0x00CF9A000000FFFF
    dq 0x00CF92000000FFFF
gdt_end:

gdt_desc:
    dw gdt_end - gdt_start - 1
    dd gdt_start

[BITS 32]
protected_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000

    push dword BOOT_INFO_ADDR

    mov eax, [0x10004]
    add eax, 0x10000
    call eax

    jmp $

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
current_cluster dd 0
kernel_size     dd 0
dir_akrylos     db "AKRYLOS    "
kernel_filename db "AKRYLOS KRN"

msg_banner      db "Press (1) or (2) key to select option:", 13, 10
                db "1. Start AkrylOS", 13, 10
                db "2. Reboot PC", 13, 10, 13, 10
                db "Select option: ", 0
msg_searching   db 13, 10, "Searching AKRYLOS\AKRYLOS.KRN...", 13, 10, 0
msg_no_kernel   db "Error: AKRYLOS\AKRYLOS.KRN not found! Press any key...", 0
msg_bad_sig     db "Error: Invalid kernel signature! Press any key...", 0
msg_ok          db "A20 enabled. Starting AkrylOS...", 13, 10, 0
msg_reboot      db 13, 10, "Rebooting...", 0
