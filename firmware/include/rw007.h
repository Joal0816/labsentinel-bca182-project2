#ifndef RW007_H
#define RW007_H

#include <stdbool.h>

/* RW007 SPI2 station-mode driver on the RT-Spark board.
 *
 * Pin map is the verified Project 1 path:
 *   SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11.
 */
bool rw007_init(void);
bool rw007_join(void);
void rw007_poll(void);
bool rw007_connected(void);
const char *rw007_ip(void);

#endif
