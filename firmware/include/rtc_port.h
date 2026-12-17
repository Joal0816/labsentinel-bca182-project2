#ifndef LABSENTINEL_RTC_PORT_H
#define LABSENTINEL_RTC_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Internal STM32F407 RTC on the fitted 32.768 kHz LSE crystal. */
bool rtc_port_init(void);
bool rtc_port_set_epoch(uint32_t epoch);
bool rtc_port_get_epoch(uint32_t *epoch);
bool rtc_port_time_valid(void);
/* Full UTC timestamp, e.g. "2026-12-17T20:11:02Z", or "unset". */
void rtc_port_format(char *buffer, size_t capacity);
/* Display/console clock, e.g. "20:11:02", or "--:--:--". */
void rtc_port_format_clock(char *buffer, size_t capacity);

#endif
