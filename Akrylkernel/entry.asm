[BITS 32]
[EXTERN _kernel_main]
[EXTERN _syscall_handler]
[EXTERN _cpu_exception_handler]
[EXTERN _sched_tick]
[GLOBAL _kernel_start]
[GLOBAL _isr_default_stub]
[GLOBAL _isr80_stub]
[GLOBAL _isr_exc_table]
[GLOBAL _isr_irq0_stub]

section .text
_kernel_start:
    pushfd
    pop eax
    and eax, 0xFFFBFFFF      ; Clear bit 18 (AC - Alignment Check)
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    xor eax, ecx
    jz .no_sse

    mov eax, 1
    cpuid
    test edx, (1 << 25)
    jz .no_sse

    ; Configure CR0: we reset EM (bit 2) and TS (bit 3), set MP (bit 1) and NE (bit 5)
    mov eax, cr0
    and ax, 0xFFF3
    or ax, 0x0022
    mov cr0, eax

    ; Setting up CR4: setting OSFXSR (bit 9) and OSXMMEXCPT (bit 10)
    mov eax, cr4
    or ax, 0x0600
    mov cr4, eax
    fninit

.no_sse:
    jmp _kernel_main

_isr_default_stub:
    iretd

; System call handler (int 0x80)
_isr80_stub:
    pushad
    push edx
    push ecx
    push ebx
    push eax
    call _syscall_handler
    add esp, 16
    mov [esp + 28], eax
    popad
    iretd

; PIT timer interrupt handler (IRQ0 -> vector 32)
_isr_irq0_stub:
    pushad              ; Save EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI
    push ds
    push es
    push fs
    push gs

    mov ax, 0x10        ; Kernel data selector
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    mov al, 0x20        ; Sending EOI to Master PIC
    out 0x20, al

    push esp            ; Pass a pointer to the saved context (ESP) to _sched_tick
    call _sched_tick
    mov esp, eax        ; Switch the stack to the task returned by the scheduler
    pop gs
    pop fs
    pop es
    pop ds
    popad               ; Restore the registers of the next task
    iretd               ; Transition to the new EIP and CS

; Макросы для исключений CPU (0..31)
%macro ISR_NOERR 1
_isr_exc_%1:
    cli
    push dword 0        ; Fake error_code
    push dword %1       ; Exception number (0..31)
    jmp _isr_exc_common
%endmacro

%macro ISR_ERR 1
_isr_exc_%1:
    cli
    push dword %1       ; error_code is already in the CPU stack
    jmp _isr_exc_common
%endmacro

; 32 Intel/AMD x86 exception vectors
ISR_NOERR 0     ; #DE Divide Error
ISR_NOERR 1     ; #DB Debug
ISR_NOERR 2     ; NMI Interrupt
ISR_NOERR 3     ; #BP Breakpoint
ISR_NOERR 4     ; #OF Overflow
ISR_NOERR 5     ; #BR BOUND Range Exceeded
ISR_NOERR 6     ; #UD Invalid Opcode
ISR_NOERR 7     ; #NM Device Not Available
ISR_ERR   8     ; #DF Double Fault
ISR_NOERR 9     ; Coprocessor Segment Overrun
ISR_ERR   10    ; #TS Invalid TSS
ISR_ERR   11    ; #NP Segment Not Present
ISR_ERR   12    ; #SS Stack-Segment Fault
ISR_ERR   13    ; #GP General Protection Fault
ISR_ERR   14    ; #PF Page Fault
ISR_NOERR 15    ; Reserved
ISR_NOERR 16    ; #MF x87 FPU Error
ISR_ERR   17    ; #AC Alignment Check
ISR_NOERR 18    ; #MC Machine Check
ISR_NOERR 19    ; #XM SIMD Floating-Point
ISR_NOERR 20    ; #VE Virtualization
ISR_ERR   21    ; #CP Control Protection
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

_isr_exc_common:
    pushad
    ; Stack: [EDI..EAX (32 bytes)], [vector (+32)], [err_code (+36)], [EIP (+40)]
    mov eax, [esp + 40] ; Failed EIP
    mov ebx, [esp + 36] ; Error code (err_code)
    mov ecx, [esp + 32] ; Vector number (0..31)
    push eax
    push ebx
    push ecx
    call _cpu_exception_handler
    add esp, 12
    popad
    add esp, 8
    iretd

section .data
_isr_exc_table:
%assign i 0
%rep 32
    dd _isr_exc_%+i
%assign i i+1
%endrep
