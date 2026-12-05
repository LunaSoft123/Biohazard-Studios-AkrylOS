[BITS 16]
[ORG 0x7C00]

jmp short start
nop

oem_name            db "AKRYLOS "
bytes_per_sector    dw 512
sectors_per_cluster db 1
reserved_sectors    dw 32
fat_count           db 2
root_entries        dw 0
total_sectors_16    dw 0
media_type          db 0xF8
fat_size_16         dw 0
sectors_per_track   dw 63
head_count          dw 16
hidden_sectors      dd 2048
total_sectors_32    dd 63488

fat_size_32         dd 512
ext_flags           dw 0
fs_version          dw 0
root_cluster        dd 2
fs_info             dw 1
backup_boot_sector  dw 6
reserved            times 12 db 0
drive_number        db 0x80
reserved1           db 0
boot_signature      db 0x29
volume_id           dd 0x20261130
volume_label        db "AKRYL DISK "
fs_type             db "FAT32   "

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov [drive_number], dl

    mov eax, [hidden_sectors]
    movzx ebx, word [reserved_sectors]
    add eax, ebx
    mov [fat_start], eax

    mov eax, [fat_size_32]
    movzx ebx, byte [fat_count]
    mul ebx
    add eax, [fat_start]
    mov [data_start], eax

    mov bx, 0x8000
    call read_sector

    mov di, 0x8000
    mov cx, 16
.search:
    push cx
    push di
    mov si, target_file
    mov cx, 11
    repe cmpsb
    pop di
    pop cx
    je .found
    add di, 32
    loop .search

    mov si, msg_no_os
    call print
    jmp $

.found:
    mov ax, [di + 26]
    sub ax, 2
    movzx eax, ax
    add eax, [data_start]

    mov cx, 8
    mov bx, 0x1000
.load:
    push eax
    push cx
    call read_sector
    pop cx
    pop eax
    inc eax
    add bx, 512
    loop .load

    mov dl, [drive_number]
    mov eax, [data_start]
    mov ecx, [fat_start]
    jmp 0x0000:0x1000

read_sector:
    pushad
    mov [dap_lba], eax
    mov [dap_off], bx

    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [drive_number]
    int 0x13

    mov si, dap
    mov ah, 0x42
    mov dl, [drive_number]
    int 0x13
    jnc .ok

    xor ah, ah
    int 0x13

    mov eax, [dap_lba]
    xor edx, edx
    movzx ecx, word [sectors_per_track]
    div ecx
    inc dl
    mov cl, dl

    xor edx, edx
    movzx ebx, word [head_count]
    div ebx
    mov ch, al
    shl ah, 6
    or cl, ah
    mov dh, dl

    mov ax, 0x0201
    mov bx, [dap_off]
    mov dl, [drive_number]
    int 0x13
    jc .err

.ok:
    popad
    ret

.err:
    mov si, msg_err
    call print
    jmp $

print:
    lodsb
    or al, al
    jz .ret
    mov ah, 0x0E
    int 0x10
    jmp print
.ret:
    ret

align 4
dap:
    db 0x10, 0
    dw 1
dap_off: dw 0
dap_seg: dw 0
dap_lba: dq 0

fat_start   dd 0
data_start  dd 0
target_file db "AKRLDR  BIN"
msg_no_os   db "No AkrylOS", 0
msg_err     db "Disk err!", 0

times 510-($-$$) db 0
dw 0xAA55
