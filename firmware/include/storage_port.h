#ifndef LABSENTINEL_STORAGE_PORT_H
#define LABSENTINEL_STORAGE_PORT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool available;
    bool log_ok;
    uint16_t boot_count;
    uint32_t capacity_bytes;
    char chip[24];
    char previous_boot_id[32];
    char boot_id[32];
} StorageInfo;

/* Probe the onboard W25Q128 on SPI2 and append one boot record to the
 * reserved last 4 KiB sector. Safe to call before the scheduler starts. */
bool storage_port_init(const char *boot_id, uint32_t rtc_epoch, bool rtc_valid);
const StorageInfo *storage_port_info(void);

#endif
