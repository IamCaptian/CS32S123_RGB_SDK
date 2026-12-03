#include "hooch_rtc_driver.h"
#include <driver/aon_rtc.h>
#include "aon_pmu_driver.h"
#include <os/os.h>
#include "cli.h"
#include <string.h>
#include <stdlib.h>

static int64_t hooch_rtc_days_from_civil(int64_t y, unsigned m, unsigned d)
{
    y -= (m <= 2);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153U * (m + (m > 2 ? 4294967293U : 9U)) + 2U) / 5U + d - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static void hooch_rtc_civil_from_days(int64_t z, int64_t *y, unsigned *m, unsigned *d)
{
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    const int64_t y_tmp = (int64_t)yoe + era * 400;
    const unsigned doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    const unsigned mp = (5U * doy + 2U) / 153U;
    const unsigned d_tmp = doy - (153U * mp + 2U) / 5U + 1U;
    const unsigned m_tmp = mp + (mp < 10U ? 3U : 4294967287U);
    *y = y_tmp + (m_tmp <= 2U);
    *m = m_tmp;
    *d = d_tmp;
}

static bool hooch_rtc_date_valid(uint16_t year, uint8_t month, uint8_t day)
{
    if (year < 1970 || year > 2099) {
        return false;
    }
    if (month < 1 || month > 12) {
        return false;
    }
    if (day < 1 || day > 31) {
        return false;
    }
    return true;
}

static bool hooch_rtc_time_valid(uint8_t hour, uint8_t minute, uint8_t second)
{
    if (hour > 23) {
        return false;
    }
    if (minute > 59) {
        return false;
    }
    if (second > 59) {
        return false;
    }
    return true;
}

bk_err_t hooch_rtc_init(void)
{
    aon_pmu_drv_lpo_src_set(0);
    return bk_aon_rtc_driver_init();
}

bk_err_t hooch_rtc_set_date(uint16_t year, uint8_t month, uint8_t day)
{
    if (!hooch_rtc_date_valid(year, month, day)) {
        return BK_ERR_PARAM;
    }

    struct timeval now = {0};
    bk_err_t ret = bk_rtc_gettimeofday(&now, NULL);
    if (ret != BK_OK) {
        now.tv_sec = 0;
        now.tv_usec = 0;
    }

    int64_t seconds_in_day = (int64_t)(now.tv_sec % 86400);
    if (seconds_in_day < 0) {
        seconds_in_day += 86400;
    }

    int64_t days = hooch_rtc_days_from_civil((int64_t)year, month, day);
    int64_t new_sec = days * 86400 + seconds_in_day;

    struct timeval tv = {0};
    tv.tv_sec = (time_t)new_sec;
    tv.tv_usec = 0;
    return bk_rtc_settimeofday(&tv, NULL);
}

bk_err_t hooch_rtc_get_date(hooch_rtc_date_t *date)
{
    if (date == NULL) {
        return BK_ERR_NULL_PARAM;
    }

    struct timeval tv = {0};
    bk_err_t ret = bk_rtc_gettimeofday(&tv, NULL);
    if (ret != BK_OK) {
        return ret;
    }

    int64_t sec = (int64_t)tv.tv_sec;
    int64_t days = sec / 86400;
    if (sec < 0 && (sec % 86400) != 0) {
        days -= 1;
    }

    int64_t y = 0;
    unsigned m = 0;
    unsigned d = 0;
    hooch_rtc_civil_from_days(days, &y, &m, &d);

    date->year = (uint16_t)y;
    date->month = (uint8_t)m;
    date->day = (uint8_t)d;
    return BK_OK;
}

bk_err_t hooch_rtc_set_time(uint8_t hour, uint8_t minute, uint8_t second)
{
    if (!hooch_rtc_time_valid(hour, minute, second)) {
        return BK_ERR_PARAM;
    }

    struct timeval tv_now = {0};
    bk_err_t ret = bk_rtc_gettimeofday(&tv_now, NULL);
    if (ret != BK_OK) {
        tv_now.tv_sec = 0;
        tv_now.tv_usec = 0;
    }

    int64_t sec = (int64_t)tv_now.tv_sec;
    int64_t days = sec / 86400;
    if (sec < 0 && (sec % 86400) != 0) {
        days -= 1;
    }

    int64_t seconds_in_day = (int64_t)hour * 3600 + (int64_t)minute * 60 + (int64_t)second;
    int64_t new_sec = days * 86400 + seconds_in_day;

    struct timeval tv = {0};
    tv.tv_sec = (time_t)new_sec;
    tv.tv_usec = 0;
    return bk_rtc_settimeofday(&tv, NULL);
}

bk_err_t hooch_rtc_get_time(hooch_rtc_time_t *time)
{
    if (time == NULL) {
        return BK_ERR_NULL_PARAM;
    }

    struct timeval tv = {0};
    bk_err_t ret = bk_rtc_gettimeofday(&tv, NULL);
    if (ret != BK_OK) {
        return ret;
    }

    int64_t sec = (int64_t)tv.tv_sec;
    int64_t seconds_in_day = sec % 86400;
    if (seconds_in_day < 0) {
        seconds_in_day += 86400;
    }

    time->hour = (uint8_t)(seconds_in_day / 3600);
    time->minute = (uint8_t)((seconds_in_day % 3600) / 60);
    time->second = (uint8_t)(seconds_in_day % 60);
    return BK_OK;
}

static void rtc_cli_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    (void)pcWriteBuffer;
    (void)xWriteBufferLen;

    if (argc < 2) {
        os_printf("Usage:\r\n");
        os_printf("  rtc init\r\n");
        os_printf("  rtc get\r\n");
        os_printf("  rtc set <year> <month> <day> [hour minute second]\r\n");
        os_printf("  rtc set_date <year> <month> <day>\r\n");
        os_printf("  rtc set_time <hour> <minute> <second>\r\n");
        return;
    }

    if (strcmp(argv[1], "init") == 0) {
        bk_err_t ret = hooch_rtc_init();
        if (ret != BK_OK) {
            os_printf("[RTC] init failed: %d\r\n", ret);
            return;
        }
        os_printf("[RTC] init ok, clock=%uHz, ms_tick=%.3f\r\n",
                  (unsigned)bk_rtc_get_clock_freq(),
                  (double)bk_rtc_get_ms_tick_count());
        return;
    }

    if (strcmp(argv[1], "get") == 0) {
        hooch_rtc_date_t date = {0};
        hooch_rtc_time_t time = {0};
        bk_err_t ret = hooch_rtc_get_date(&date);
        if (ret != BK_OK) {
            os_printf("[RTC] get failed: %d\r\n", ret);
            return;
        }
        ret = hooch_rtc_get_time(&time);
        if (ret != BK_OK) {
            os_printf("[RTC] get failed: %d\r\n", ret);
            return;
        }
        os_printf("[RTC] %04u-%02u-%02u %02u:%02u:%02u\r\n",
                  date.year, date.month, date.day,
                  time.hour, time.minute, time.second);
        return;
    }

    if (strcmp(argv[1], "set") == 0) {
        if (argc != 5 && argc != 8) {
            os_printf("Usage: rtc set <year> <month> <day> [hour minute second]\r\n");
            return;
        }

        uint16_t year = (uint16_t)atoi(argv[2]);
        uint8_t month = (uint8_t)atoi(argv[3]);
        uint8_t day = (uint8_t)atoi(argv[4]);

        bk_err_t ret = hooch_rtc_set_date(year, month, day);
        if (ret != BK_OK) {
            os_printf("[RTC] set failed: %d\r\n", ret);
            return;
        }

        if (argc == 8) {
            uint8_t hour = (uint8_t)atoi(argv[5]);
            uint8_t minute = (uint8_t)atoi(argv[6]);
            uint8_t second = (uint8_t)atoi(argv[7]);
            ret = hooch_rtc_set_time(hour, minute, second);
            if (ret != BK_OK) {
                os_printf("[RTC] set failed: %d\r\n", ret);
                return;
            }
            os_printf("[RTC] set ok: %04u-%02u-%02u %02u:%02u:%02u\r\n",
                      year, month, day, hour, minute, second);
        } else {
            os_printf("[RTC] set ok: %04u-%02u-%02u\r\n", year, month, day);
        }
        return;
    }

    if (strcmp(argv[1], "set_date") == 0) {
        if (argc != 5) {
            os_printf("Usage: rtc set_date <year> <month> <day>\r\n");
            return;
        }

        uint16_t year = (uint16_t)atoi(argv[2]);
        uint8_t month = (uint8_t)atoi(argv[3]);
        uint8_t day = (uint8_t)atoi(argv[4]);

        bk_err_t ret = hooch_rtc_set_date(year, month, day);
        if (ret != BK_OK) {
            os_printf("[RTC] set_date failed: %d\r\n", ret);
            return;
        }

        os_printf("[RTC] set_date ok: %04u-%02u-%02u\r\n", year, month, day);
        return;
    }

    if (strcmp(argv[1], "set_time") == 0) {
        if (argc != 5) {
            os_printf("Usage: rtc set_time <hour> <minute> <second>\r\n");
            return;
        }

        uint8_t hour = (uint8_t)atoi(argv[2]);
        uint8_t minute = (uint8_t)atoi(argv[3]);
        uint8_t second = (uint8_t)atoi(argv[4]);

        bk_err_t ret = hooch_rtc_set_time(hour, minute, second);
        if (ret != BK_OK) {
            os_printf("[RTC] set_time failed: %d\r\n", ret);
            return;
        }

        os_printf("[RTC] set_time ok: %02u:%02u:%02u\r\n", hour, minute, second);
        return;
    }

    os_printf("Unknown subcommand: %s\r\n", argv[1]);
}

static const struct cli_command s_rtc_cli_cmds[] = {
    {"rtc", "RTC test: rtc {init|get|set|set_date|set_time}", rtc_cli_cmd},
};

void hooch_rtc_cli_register(void)
{
    cli_register_commands(s_rtc_cli_cmds, sizeof(s_rtc_cli_cmds) / sizeof(struct cli_command));
}
