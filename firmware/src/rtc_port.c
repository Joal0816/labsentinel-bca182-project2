#include "rtc_port.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>
#include <string.h>

#define RTC_MAGIC 0x4C535254UL /* "LSRT" */
#define RTC_BKP_MAGIC_REG RTC_BKP_DR0
#define RTC_MIN_EPOCH 946684800UL  /* 2000-01-01T00:00:00Z */
#define RTC_MAX_EPOCH 4102444799UL /* 2099-12-31T23:59:59Z */

static RTC_HandleTypeDef s_rtc;
static SemaphoreHandle_t s_rtc_mutex;
static volatile bool s_lse_ready;
static volatile bool s_time_valid;

static bool is_leap_year(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static unsigned int days_in_month(int year, int month)
{
    static const unsigned char days[12] = {
        31U, 28U, 31U, 30U, 31U, 30U,
        31U, 31U, 30U, 31U, 30U, 31U,
    };
    if (month == 2 && is_leap_year(year)) return 29U;
    return days[month - 1];
}

static bool epoch_to_fields(uint32_t epoch, int *year, int *month, int *day,
                            int *hour, int *minute, int *second)
{
    uint32_t remaining = epoch;
    int y = 1970;
    while (y <= 2099) {
        const uint32_t year_seconds = (uint32_t)(is_leap_year(y) ? 366 : 365) * 86400UL;
        if (remaining < year_seconds) break;
        remaining -= year_seconds;
        y++;
    }
    if (y > 2099) return false;

    int m = 1;
    while (m <= 12) {
        const uint32_t month_seconds = (uint32_t)days_in_month(y, m) * 86400UL;
        if (remaining < month_seconds) break;
        remaining -= month_seconds;
        m++;
    }
    if (m > 12) return false;

    *year = y;
    *month = m;
    *day = (int)(remaining / 86400UL) + 1;
    remaining %= 86400UL;
    *hour = (int)(remaining / 3600UL);
    remaining %= 3600UL;
    *minute = (int)(remaining / 60UL);
    *second = (int)(remaining % 60UL);
    return true;
}

static bool fields_to_epoch(int year, int month, int day, int hour,
                            int minute, int second, uint32_t *epoch)
{
    if (year < 1970 || year > 2099 || month < 1 || month > 12 ||
        day < 1 || day > (int)days_in_month(year, month) ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
        second < 0 || second > 59) {
        return false;
    }
    uint32_t total = 0U;
    for (int y = 1970; y < year; ++y) {
        total += (uint32_t)(is_leap_year(y) ? 366 : 365) * 86400UL;
    }
    for (int m = 1; m < month; ++m) {
        total += (uint32_t)days_in_month(year, m) * 86400UL;
    }
    total += (uint32_t)(day - 1) * 86400UL;
    total += (uint32_t)hour * 3600UL;
    total += (uint32_t)minute * 60UL;
    total += (uint32_t)second;
    *epoch = total;
    return true;
}

static bool rtc_write_epoch_locked(uint32_t epoch)
{
    int year, month, day, hour, minute, second;
    if (!epoch_to_fields(epoch, &year, &month, &day, &hour, &minute, &second) ||
        year < 2000) {
        return false;
    }

    RTC_TimeTypeDef time = {
        .Hours = (uint8_t)hour,
        .Minutes = (uint8_t)minute,
        .Seconds = (uint8_t)second,
        .TimeFormat = RTC_HOURFORMAT_24,
        .DayLightSaving = RTC_DAYLIGHTSAVING_NONE,
        .StoreOperation = RTC_STOREOPERATION_RESET,
    };
    RTC_DateTypeDef date = {
        .Year = (uint8_t)(year - 2000),
        .Month = (uint8_t)month,
        .Date = (uint8_t)day,
        .WeekDay = RTC_WEEKDAY_MONDAY,
    };
    if (HAL_RTC_SetTime(&s_rtc, &time, RTC_FORMAT_BIN) != HAL_OK) return false;
    if (HAL_RTC_SetDate(&s_rtc, &date, RTC_FORMAT_BIN) != HAL_OK) return false;
    HAL_RTCEx_BKUPWrite(&s_rtc, RTC_BKP_MAGIC_REG, RTC_MAGIC);
    return true;
}

bool rtc_port_init(void)
{
    s_lse_ready = false;
    s_time_valid = false;
    s_rtc.Instance = RTC;
    if (s_rtc_mutex == NULL) {
        s_rtc_mutex = xSemaphoreCreateMutex();
        if (s_rtc_mutex == NULL) {
            printf("rtc: mutex allocation failed\r\n");
            return false;
        }
    }

    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();

    RCC_OscInitTypeDef oscillator = {0};
    oscillator.OscillatorType = RCC_OSCILLATORTYPE_LSE;
    oscillator.LSEState = RCC_LSE_ON;
    oscillator.PLL.PLLState = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&oscillator) != HAL_OK) {
        printf("rtc: LSE unavailable; wall clock disabled\r\n");
        return false;
    }

    RCC_PeriphCLKInitTypeDef periph = {0};
    periph.PeriphClockSelection = RCC_PERIPHCLK_RTC;
    periph.RTCClockSelection = RCC_RTCCLKSOURCE_LSE;
    if (HAL_RCCEx_PeriphCLKConfig(&periph) != HAL_OK) {
        printf("rtc: clock selection failed\r\n");
        return false;
    }
    __HAL_RCC_RTC_ENABLE();

    const uint32_t saved = HAL_RTCEx_BKUPRead(&s_rtc, RTC_BKP_MAGIC_REG);
    if (saved == RTC_MAGIC) {
        s_lse_ready = true;
        s_time_valid = true;
        return true;
    }

    s_rtc.Init.HourFormat = RTC_HOURFORMAT_24;
    s_rtc.Init.AsynchPrediv = 0x7F;
    s_rtc.Init.SynchPrediv = 0xFF;
    s_rtc.Init.OutPut = RTC_OUTPUT_DISABLE;
    s_rtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
    s_rtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
    if (HAL_RTC_Init(&s_rtc) != HAL_OK) {
        printf("rtc: init failed\r\n");
        return false;
    }

    /* Tick from a valid calendar baseline, but leave time_valid false until
     * the host explicitly synchronizes the clock. */
    (void)rtc_write_epoch_locked(RTC_MIN_EPOCH);
    HAL_RTCEx_BKUPWrite(&s_rtc, RTC_BKP_MAGIC_REG, 0U);
    s_lse_ready = true;
    return true;
}

bool rtc_port_set_epoch(uint32_t epoch)
{
    if (!s_lse_ready || epoch < RTC_MIN_EPOCH || epoch > RTC_MAX_EPOCH) return false;
    if (s_rtc_mutex == NULL ||
        xSemaphoreTake(s_rtc_mutex, pdMS_TO_TICKS(100U)) != pdTRUE) {
        return false;
    }

    const bool ok = rtc_write_epoch_locked(epoch);
    (void)xSemaphoreGive(s_rtc_mutex);
    if (ok) s_time_valid = true;
    return ok;
}

bool rtc_port_get_epoch(uint32_t *epoch)
{
    if (!s_lse_ready || !s_time_valid || epoch == NULL) return false;
    if (s_rtc_mutex == NULL ||
        xSemaphoreTake(s_rtc_mutex, pdMS_TO_TICKS(100U)) != pdTRUE) {
        return false;
    }

    RTC_TimeTypeDef time = {0};
    RTC_DateTypeDef date = {0};
    const bool ok_time = HAL_RTC_GetTime(&s_rtc, &time, RTC_FORMAT_BIN) == HAL_OK;
    const bool ok_date = HAL_RTC_GetDate(&s_rtc, &date, RTC_FORMAT_BIN) == HAL_OK;
    (void)xSemaphoreGive(s_rtc_mutex);
    if (!ok_time || !ok_date) return false;

    return fields_to_epoch(2000 + date.Year, date.Month, date.Date,
                           time.Hours, time.Minutes, time.Seconds, epoch);
}

bool rtc_port_time_valid(void)
{
    return s_lse_ready && s_time_valid;
}

void rtc_port_format(char *buffer, size_t capacity)
{
    if (buffer == NULL || capacity == 0U) return;
    uint32_t epoch = 0U;
    int year, month, day, hour, minute, second;
    if (!rtc_port_get_epoch(&epoch) ||
        !epoch_to_fields(epoch, &year, &month, &day, &hour, &minute, &second)) {
        (void)snprintf(buffer, capacity, "unset");
        return;
    }
    (void)snprintf(buffer, capacity, "%04d-%02d-%02dT%02d:%02d:%02dZ",
                   year, month, day, hour, minute, second);
}

void rtc_port_format_clock(char *buffer, size_t capacity)
{
    if (buffer == NULL || capacity == 0U) return;
    uint32_t epoch = 0U;
    int year, month, day, hour, minute, second;
    if (!rtc_port_get_epoch(&epoch) ||
        !epoch_to_fields(epoch, &year, &month, &day, &hour, &minute, &second)) {
        (void)snprintf(buffer, capacity, "--:--:--");
        return;
    }
    (void)snprintf(buffer, capacity, "%02d:%02d:%02d", hour, minute, second);
}
