#include "time.h"
#include "../Akrylkernel/systable.h"
#include "../Akrylkernel/hal/io.h"

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

static uint8_t cmos_read(uint8_t reg) {
    // Bit 0x80 masks the NMI while reading the register
    outb(CMOS_ADDR, 0x80 | reg);
    return inb(CMOS_DATA);
}

static int cmos_updating(void) {
    outb(CMOS_ADDR, 0x80 | 0x0A);
    return (inb(CMOS_DATA) & 0x80) != 0;
}

static uint8_t bcd_to_bin(uint8_t val) {
    return (uint8_t)((val & 0x0F) + ((val >> 4) * 10));
}

static void cmos_read_snapshot(uint8_t* sec, uint8_t* min, uint8_t* hour,
                               uint8_t* day, uint8_t* month, uint8_t* year, uint8_t* century) {
    while (cmos_updating()) {
        __asm__ __volatile__("pause");
    }

    *sec     = cmos_read(0x00);
    *min     = cmos_read(0x02);
    *hour    = cmos_read(0x04);
    *day     = cmos_read(0x07);
    *month   = cmos_read(0x08);
    *year    = cmos_read(0x09);
    *century = cmos_read(0x32);
}

void rtc_get_time(uint8_t* hour, uint8_t* min, uint8_t* sec) {
    uint8_t s1, m1, h1, d1, mo1, y1, c1;
    uint8_t s2, m2, h2, d2, mo2, y2, c2;

    // Double reading ensures that the data has not changed on a second boundary
    do {
        cmos_read_snapshot(&s1, &m1, &h1, &d1, &mo1, &y1, &c1);
        cmos_read_snapshot(&s2, &m2, &h2, &d2, &mo2, &y2, &c2);
    } while (s1 != s2 || m1 != m2 || h1 != h2);

    uint8_t reg_b = cmos_read(0x0B);

    // If CMOS stores values ​​in BCD (bit 2 of register B == 0)
    if (!(reg_b & 0x04)) {
        s1 = bcd_to_bin(s1);
        m1 = bcd_to_bin(m1);
        h1 = (uint8_t)(((h1 & 0x0F) + (((h1 & 0x70) >> 4) * 10)) | (h1 & 0x80));
    }

    // Convert from 12-hour to 24-hour format if necessary
    if (!(reg_b & 0x02) && (h1 & 0x80)) {
        h1 = (uint8_t)(((h1 & 0x7F) + 12) % 24);
    }

    // Return NMI permission
    outb(CMOS_ADDR, 0x00);

    if (hour) *hour = h1;
    if (min)  *min  = m1;
    if (sec)  *sec  = s1;
}

void rtc_get_date(uint8_t* day, uint8_t* month, uint16_t* year) {
    uint8_t s1, m1, h1, d1, mo1, y1, c1;
    uint8_t s2, m2, h2, d2, mo2, y2, c2;

    do {
        cmos_read_snapshot(&s1, &m1, &h1, &d1, &mo1, &y1, &c1);
        cmos_read_snapshot(&s2, &m2, &h2, &d2, &mo2, &y2, &c2);
    } while (d1 != d2 || mo1 != mo2 || y1 != y2);

    uint8_t reg_b = cmos_read(0x0B);

    if (!(reg_b & 0x04)) {
        d1  = bcd_to_bin(d1);
        mo1 = bcd_to_bin(mo1);
        y1  = bcd_to_bin(y1);
        c1  = bcd_to_bin(c1);
    }

    outb(CMOS_ADDR, 0x00);

    uint16_t full_year = (c1 >= 19 && c1 <= 21) ? (uint16_t)(c1 * 100 + y1) : (uint16_t)(2000 + y1);

    if (day)   *day   = d1;
    if (month) *month = mo1;
    if (year)  *year  = full_year;
}

int driver_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC) return 0;

    SYS_TABLE->time_get = rtc_get_time;
    SYS_TABLE->date_get = rtc_get_date;
    return 1;
}
