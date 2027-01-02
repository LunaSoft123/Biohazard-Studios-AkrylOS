#ifndef DRV_CPUID_H
#define DRV_CPUID_H

#include <stdint.h>

void     drv_cpu_get_vendor(char* out_vendor13);
uint32_t drv_cpu_get_features(void);
int      driver_main(void);

#endif
