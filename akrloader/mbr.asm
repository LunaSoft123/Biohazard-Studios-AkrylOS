[BITS 16]
[ORG 0x0600]

start_mbr:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    mov si, 0x7C00
    mov di, 0x0600
    mov cx, 256
    rep movsw

    jmp 0x0000:.relocated

.relocated:
    sti
    mov [boot_drive], dl

    mov si, partition_table
    mov cx, 4
.find_active:
    cmp byte [si], 0x80
    je .found_partition
    add si, 16
    loop .find_active

    mov si, msg_no_part
    call print_str
    jmp .halt

.found_partition:
    mov [part_entry_ptr], si
    mov eax, [si + 8]
    mov [dap_lba], eax

    ; 1. Try the disk transferred to BIOS [boot_drive]
    mov dl, [boot_drive]
    call .try_read_lba
    jnc .check_vbr

    ; 2. Fallback for VMware: trying HDD0 (0x80) and HDD1 (0x81)
    mov byte [boot_drive], 0x80
    mov dl, 0x80
    call .try_read_lba
    jnc .check_vbr

    mov byte [boot_drive], 0x81
    mov dl, 0x81
    call .try_read_lba
    jc .read_error

.check_vbr:
    cmp word [0x7DFE], 0xAA55
    jne .invalid_vbr

    mov dl, [boot_drive]
    mov si, [part_entry_ptr]
    jmp 0x0000:0x7C00

.try_read_lba:
    push dx
    mov ah, 0x41
    mov bx, 0x55AA
    int 0x13
    pop dx

    mov si, dap
    mov ah, 0x42
    int 0x13
    ret

.read_error:
    mov si, msg_disk_err
    call print_str
    jmp .halt

.invalid_vbr:
    mov si, msg_bad_vbr
    call print_str

.halt:
    cli
    hlt
    jmp .halt

print_str:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    int 0x10
    jmp print_str
.done:
    ret

align 4
dap:
    db 0x10, 0
    dw 1
    dw 0x7C00
    dw 0x0000
dap_lba:
    dq 0

boot_drive     db 0
part_entry_ptr dw 0

msg_no_part    db "MBR Error: No active partition found.", 0
msg_disk_err   db "MBR Error: Disk read failure.", 0
msg_bad_vbr    db "MBR Error: Invalid boot sector (missing 0xAA55).", 0

times 446 - ($ - $$) db 0

partition_table:
    db 0x80
    db 0x01, 0x01, 0x00
    db 0x0C
    db 0xFE, 0x3F, 0x03
    dd 2048
    dd 63488

    times 48 db 0

dw 0xAA55
