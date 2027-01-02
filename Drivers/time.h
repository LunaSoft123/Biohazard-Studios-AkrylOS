#ifndef TIME_H
#define TIME_H

#include <stdint.h>

void rtc_get_time(uint8_t* hour, uint8_t* min, uint8_t* sec);
void rtc_get_date(uint8_t* day, uint8_t* month, uint16_t* year);

#endif
