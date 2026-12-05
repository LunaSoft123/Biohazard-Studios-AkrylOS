[BITS 32]
[EXTERN _kernel_main]
[EXTERN _syscall_handler]
[EXTERN _cpu_exception_handler]
[GLOBAL _kernel_start]
[GLOBAL _isr_default_stub]
[GLOBAL _isr80_stub]
[GLOBAL _isr_exc_table]

section .text
_kernel_start:
    jmp _kernel_main

_isr_default_stub:
    iretd

; Обработчик системных вызовов (int 0x80)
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

; Макросы для исключений CPU (0..31)
%macro ISR_NOERR 1
_isr_exc_%1:
    cli
    push dword 0        ; Фиктивный error_code
    push dword %1       ; Номер исключения (0..31)
    jmp _isr_exc_common
%endmacro

%macro ISR_ERR 1
_isr_exc_%1:
    cli
    push dword %1       ; error_code уже в стеке от CPU
    jmp _isr_exc_common
%endmacro

; 32 вектора исключений Intel/AMD x86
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
    ; Стек: [EDI..EAX (32 байта)], [vector (+32)], [err_code (+36)], [EIP (+40)]
    mov eax, [esp + 40] ; Сбойный EIP
    mov ebx, [esp + 36] ; Код ошибки (err_code)
    mov ecx, [esp + 32] ; Номер вектора (0..31)
    push eax
    push ebx
    push ecx
    call _cpu_exception_handler
    ; Возврата сюда не будет (система остановится в kernel_bugcheck)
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
