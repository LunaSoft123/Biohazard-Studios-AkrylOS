#include <stdint.h>

static inline void sys_print(const char* str) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(1), "b"(str) : "memory");
}

void prog_main(void) {
    sys_print("\n====================================================\n");
    sys_print("  AkrylOS [Version 0.1] - Credits & Architecture\n");
    sys_print("====================================================\n\n");
    sys_print("  Idea, Architecture & Lead Author:\n");
    sys_print("    Biohazard Studios\n\n");
    sys_print("  Code Implementation & Technical Co-Pilot:\n");
    sys_print("    AI Assistant (Pair Programming)\n\n");
    sys_print("  System Design:\n");
    sys_print("    - 32-bit Microkernel (AKRYLOS.KRN)\n");
    sys_print("    - Hardware Abstraction Layer (HAL.LBA)\n");
    sys_print("    - Modular Drivers (.ADR) & Session Manager\n");
    sys_print("====================================================\n\n");
}
