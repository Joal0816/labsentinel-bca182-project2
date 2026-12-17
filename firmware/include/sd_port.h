#ifndef LABSENTINEL_SD_PORT_H
#define LABSENTINEL_SD_PORT_H

#include <stdbool.h>

/* Probe the fitted TF/microSD socket via SDIO (4-bit pins) and read block 0
 * without writing. Returns true when a card is identified. */
bool sd_port_init(void);

#endif
