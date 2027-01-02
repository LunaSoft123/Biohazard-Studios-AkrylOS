[BITS 16]
[ORG 0x7C00]

AKRLDR_ADDR equ 0x1000
DIR_BUF     equ 0x8000

jmp short boot_start
nop

OEMName             db "AKRYLOS "
BytesPerSec         dw 512
SecPerClus          db 1
RsvdSecCnt          dw 32
NumFATs             db 2
RootEntCnt          dw 0
TotSec16            dw 0
Media               db 0xF8
FATSz16             dw 0
SecPerTrk           dw 63
NumHeads            dw 255
HiddenSecs          dd 2048
TotSec32            dd 65536

FATSz32             dd 512
ExtFlags            dw 0
FSVer               dw 0
RootClus            dd 2
FSInfo              dw 1
BkBootSec           dw 6
Reserved            times 12 db 0
DriveNum            db 0x80
Reserved1           db 0
BootSig             db 0x29
VolID               dd 0x20260001
VolLab              db "AKRYLOS    "
FilSysType          db "FAT32   "

boot_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov [DriveNum], dl

    ; fat_start = HiddenSecs + RsvdSecCnt
    mov eax, [HiddenSecs]
    movzx ebx, word [RsvdSecCnt]
    add eax, ebx
    mov [fat_start], eax

    ; data_start = fat_start + NumFATs * FATSz32
    movzx ecx, byte [NumFATs]
    mov ebx, [FATSz32]
.calc_data:
    add eax, ebx
    loop .calc_data
    mov [data_start], eax

    mov eax, [RootClus]

.search_cluster:
    cmp eax, 0x0FFFFFF8
    jae err_halt
    mov [curr_clus], eax

    sub eax, 2
    add eax, [data_start]
    mov bx, DIR_BUF
    call read_sector

    mov di, DIR_BUF
    mov cx, 16
.scan_entry:
    cmp byte [di], 0
    je err_halt
    push cx
    push di
    mov si, target_file
    mov cx, 11
    repe cmpsb
    pop di
    pop cx
    je .file_found
    add di, 32
    loop .scan_entry

    mov eax, [curr_clus]
    call next_cluster
    jmp .search_cluster

.file_found:
    mov ax, [di + 20]
    shl eax, 16
    mov ax, [di + 26]
    mov bx, AKRLDR_ADDR

.load_loop:
    cmp eax, 0x0FFFFFF8
    jae .boot_akrldr
    mov [curr_clus], eax

    sub eax, 2
    add eax, [data_start]
    push bx
    call read_sector
    pop bx
    add bx, 512

    mov eax, [curr_clus]
    call next_cluster
    jmp .load_loop

.boot_akrldr:
    mov dl, [DriveNum]
    mov eax, [data_start]
    mov ecx, [fat_start]
    jmp 0x0000:AKRLDR_ADDR

next_cluster:
    push bx
    shl eax, 2
    mov edx, eax
    shr eax, 9
    add eax, [fat_start]
    and edx, 511
    push edx

    mov bx, DIR_BUF
    call read_sector

    pop edx
    mov si, DIR_BUF
    add si, dx
    mov eax, [si]
    and eax, 0x0FFFFFFF
    pop bx
    ret

read_sector:
    mov [dap_lba], eax
    mov [dap_off], bx
    mov si, dap
    mov ah, 0x42
    mov dl, [DriveNum]
    int 0x13
    jc err_halt
    ret

err_halt:
    mov si, msg_err
.loop:
    lodsb
    or al, al
    jz .hang
    mov ah, 0x0E
    int 0x10
    jmp .loop
.hang:
    cli
    hlt
    jmp .hang

align 4
dap:
    db 0x10, 0
    dw 1
dap_off: dw 0
dap_seg: dw 0
dap_lba: dq 0

fat_start   dd 0
data_start  dd 0
curr_clus   dd 0

target_file db "AKRLDR  BIN"
msg_err     db "VBR ERR", 0

times 510 - ($ - $$) db 0
dw 0xAA55
