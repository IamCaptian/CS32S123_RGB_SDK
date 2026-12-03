#ifndef _HOOCH_RTC_DRIVER_H_
#define _HOOCH_RTC_DRIVER_H_

#include <stdint.h>
#include <common/bk_err.h>

typedef struct
{
    uint16_t year;
    uint8_t month;
    uint8_t day;
} hooch_rtc_date_t;

typedef struct
{
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} hooch_rtc_time_t;

bk_err_t hooch_rtc_init(void);
bk_err_t hooch_rtc_set_date(uint16_t year, uint8_t month, uint8_t day);
bk_err_t hooch_rtc_get_date(hooch_rtc_date_t *date);
bk_err_t hooch_rtc_set_time(uint8_t hour, uint8_t minute, uint8_t second);
bk_err_t hooch_rtc_get_time(hooch_rtc_time_t *time);
void hooch_rtc_cli_register(void);

#endif
