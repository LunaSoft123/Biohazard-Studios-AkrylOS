#include "cpuid.h"
#include "../Akrylkernel/systable.h"

static void run_cpuid(uint32_t leaf, uint32_t* eax, uint32_t* ebx, uint32_t* ecx, uint32_t* edx) {
    uint32_t a = leaf, b = 0, c = 0, d = 0;
    __asm__ __volatile__(
        "cpuid"
        : "+a"(a), "=b"(b), "+c"(c), "=d"(d)
    );
    if (eax) *eax = a;
    if (ebx) *ebx = b;
    if (ecx) *ecx = c;
    if (edx) *edx = d;
}

static void put_u32_le(char* dst, uint32_t val) {
    dst[0] = (char)(val & 0xFF);
    dst[1] = (char)((val >> 8) & 0xFF);
    dst[2] = (char)((val >> 16) & 0xFF);
    dst[3] = (char)((val >> 24) & 0xFF);
}

void drv_cpu_get_vendor(char* out_name49) {
    if (!out_name49) return;

    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;

    // 1. Check for support for extended leaves Brand String (0x80000002..0x80000004)
    run_cpuid(0x80000000U, &eax, &ebx, &ecx, &edx);
    if (eax >= 0x80000004U) {
        char raw[49];
        for (int i = 0; i < 3; i++) {
            run_cpuid(0x80000002U + (uint32_t)i, &eax, &ebx, &ecx, &edx);
            put_u32_le(raw + i * 16 + 0,  eax);
            put_u32_le(raw + i * 16 + 4,  ebx);
            put_u32_le(raw + i * 16 + 8,  ecx);
            put_u32_le(raw + i * 16 + 12, edx);
        }
        raw[48] = '\0';

        // Remove leading spaces (Intel often adds spaces at the beginning of a line)
        int start = 0;
        while (raw[start] == ' ') start++;

        if (raw[start] != '\0') {
            int j = 0;
            while (raw[start + j] && j < 48) {
                out_name49[j] = raw[start + j];
                j++;
            }
            out_name49[j] = '\0';
            return;
        }
    }

    // 2. Fallback option for older CPUs without Brand String (vendor 12 bytes)
    run_cpuid(0, &eax, &ebx, &ecx, &edx);
    put_u32_le(out_name49 + 0, ebx);
    put_u32_le(out_name49 + 4, edx);
    put_u32_le(out_name49 + 8, ecx);
    out_name49[12] = '\0';
}

uint32_t drv_cpu_get_features(void) {
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    run_cpuid(0, &eax, &ebx, &ecx, &edx);
    if (eax < 1) return 0;

    run_cpuid(1, &eax, &ebx, &ecx, &edx);

    uint32_t flags = 0;
    if (edx & (1U << 0))  flags |= (1U << 0); // FPU
    if (edx & (1U << 23)) flags |= (1U << 1); // MMX
    if (edx & (1U << 25)) flags |= (1U << 2); // SSE
    if (edx & (1U << 26)) flags |= (1U << 3); // SSE2
    return flags;
}

int driver_main(void) {
    SYS_TABLE->cpu_get_vendor   = drv_cpu_get_vendor;
    SYS_TABLE->cpu_get_features = drv_cpu_get_features;
    return 1;
}
